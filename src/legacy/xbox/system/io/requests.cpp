#include "io/requests.hpp"

#include "ke/ke.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::io {
namespace {
// How long a read takes when the clock is stepped, so that every run is the same: a seek, and twenty bytes in a microsecond.
constexpr uint64_t kSeek = 500'000, kNanosecondsPerByte = 50;
constexpr int32_t kApcBoost = 2;

struct Requests {
    std::set<std::shared_ptr<Request>> pending;
    uint32_t apc_free = 0, apc_drop = 0;                            // KernelRoutine and RundownRoutine of our APCs
    // The host may still write into a request's bytes, and tells the processor when it is done. After this it does not.
    ~Requests() {
        for (const std::shared_ptr<Request>& r : pending) {
            size_t bytes = 0;
            if (r->io) { nue_io_wait(r->io, -1, &bytes); nue_io_release(r->io); }
            r->io = 0;
            r->done = true;
            r->node.reset();
        }
    }
};
void host_done(Request& r) { size_t bytes = 0; if (r.io) nue_io_wait(r.io, -1, &bytes); }

void ApcFree(X86Context& ctx, uint32_t apc, uint32_t, uint32_t, uint32_t, uint32_t) { Kernel::of(ctx).free(apc); }
void ApcDrop(X86Context& ctx, uint32_t apc) { Kernel::of(ctx).free(apc); }

// The routine is called with the context of the call and the status block. The one of ReadFileEx waits for an alertable wait of its thread; any other runs at once, as the
// kernel's own do.
void queue_apc(Request& r) {
    Kernel& k = r.k;
    const uint32_t apc = k.allocate(sizeof(KApc));
    if (!apc) return;
    constexpr uint32_t kDispatcher = loader::ordinal_of("NtUserIoApcDispatcher");
    const Requests& all = k.state<Requests>();
    ke::fill_apc(k, apc, r.thread, all.apc_free, all.apc_drop, r.apc, r.apc == k.bridge.exports().address(kDispatcher), r.context);
    if (!k.dispatcher.insert_apc(apc, r.status_block, 0, kApcBoost)) k.free(apc);          // the thread is ending
}

FileObject& body(Request& r) { return *r.k.ptr<FileObject>(r.file); }

void release(Request& r) {
    r.done = true;
    Kernel& k = r.k;
    if (r.synchronous && --body(r).LockCount >= 0) k.dispatcher.set_event(r.file + uint32_t(offsetof(FileObject, Lock)));
    r.node.reset();
    k.state<Requests>().pending.erase(r.shared_from_this());
    if (r.event) k.objects.dereference(r.event);
    k.objects.dereference(r.thread);
    k.objects.dereference(r.file);
}

void tell(Request& r) {
    Kernel& k = r.k;
    if (r.status_block) *k.ptr<IoStatusBlock>(r.status_block) = {r.status, r.information};
    if (r.event) k.dispatcher.set_event(r.event);
    if (!r.event || r.synchronous) {
        body(r).FinalStatus = r.status;
        k.dispatcher.set_event(r.file + uint32_t(offsetof(FileObject, Event)));
    }
    if (r.apc) queue_apc(r);
    else if (const uint32_t port = body(r).CompletionContext; port && r.context) {
        const CompletionContext c = *k.ptr<CompletionContext>(port);
        if (!k.dispatcher.post_completion(c.Port, c.Key, r.context, r.status, r.information)) k.log_once("xboxkrnl: no memory for the packet of a completion port");
    }
}

void hand_over(Request& r) {                                        // what the host has read
    if (NUE_FAILED(r.io_result) && r.io_result != NUE_ERR_END_OF_DATA) {
        r.status = status_of(r.io_result);
        r.information = 0;
        r.k.bridge.log("xbox: the host could not read " + host_path(*r.node->volume, r.node->path));
        return;
    }
    if (!there(r.k, r.pieces)) { r.status = kStatusAccessViolation; r.information = 0; return; }
    size_t at = 0;
    for (const Piece& p : r.pieces) {
        const size_t n = std::min<size_t>(p.bytes, r.io_bytes - at);
        if (n) std::memcpy(r.k.ptr<uint8_t>(p.address), r.bytes.data() + at, n);
        at += n;
    }
    r.information = uint32_t(at);
}
void conclude(Request& r) {
    if (r.done) return;                                             // its thread ended before it did
    host_done(r);                                                   // also when it told us: its thread may still be on the way out of arrived()
    if (r.io) nue_io_release(r.io);
    r.io = 0;
    if (r.reading) hand_over(r);
    tell(r);
    if (!r.synchronous) release(r);                                 // whoever waits for a synchronous one does it
    else { r.done = true; r.k.state<Requests>().pending.erase(r.shared_from_this()); }
}
void conclude_later(Request& r) { conclude(r); r.k.processor().reschedule(); }              // from what the processor was given for later
void NUE_CALL arrived(void* request, nue_io_request, nue_result result, size_t bytes) {      // on a thread of the host
    Request& r = *static_cast<Request*>(request);
    r.io_result = result;
    r.io_bytes = bytes;
    r.k.processor().post([self = r.shared_from_this()] { conclude_later(*self); });
}

// Whether the calling thread can wait: there is one, and its IRQL lets others run.
bool may_wait(Kernel& k) { return k.processor().current().id && k.processor().irql() < kDispatchLevel && !k.processor().in_interrupt(); }

NtStatus outcome(const std::shared_ptr<Request>& r) {
    if (!r->synchronous) return kStatusPending;
    Kernel& k = r->k;
    if (!may_wait(k)) {
        host_done(*r);
        conclude(*r);
    }
    const uint32_t event = r->file + uint32_t(offsetof(FileObject, Event));
    // User APCs run in between when the file was opened for that. The request goes on: the console cannot call it back either.
    while (!r->done) k.dispatcher.wait(event, !r->done && body(*r).Flags & kAlertableFile, nullptr);
    const NtStatus status = r->status;
    release(*r);
    return status;
}

// The requests of a thread that ends: their status blocks may lie on its stack.
void end_requests(Kernel& k, uint32_t thread) {
    std::vector<std::shared_ptr<Request>> mine;
    for (const std::shared_ptr<Request>& r : k.state<Requests>().pending) if (r->thread == thread) mine.push_back(r);
    for (const std::shared_ptr<Request>& r : mine) {
        host_done(*r);
        conclude(*r);
        if (r->synchronous) release(*r);                            // nobody is left who would
    }
}
}  // namespace

NtStatus begin(Kernel& k, uint32_t handle, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint8_t access, std::shared_ptr<Request>& r) {
    uint32_t file = 0, signal = 0;
    if (const NtStatus status = k.objects.find(handle, ObjectType::File, file); status != kStatusSuccess) return status;
    const FileObject& f = *k.ptr<FileObject>(file);
    OpenFile* const open = k.objects.host<OpenFile>(file);
    if (!open) return kStatusInvalidDeviceRequest;                  // made by a driver of the title, not by us
    if (access && !(f.Access & access)) return kStatusAccessDenied;
    if (f.CompletionContext && apc) return kStatusInvalidParameter;
    if (event) {
        if (const NtStatus status = k.objects.find(event, ObjectType::Event, signal); status != kStatusSuccess) return status;
    }
    r = std::make_shared<Request>(k);
    r->file = file;
    r->event = signal;
    r->thread = k.processor().current().kthread;
    r->apc = apc;
    r->context = context;
    r->status_block = status_block;
    r->open = open;
    r->node = open->node;
    for (const uint32_t object : {r->file, r->event, r->thread}) if (object) k.objects.reference(object);
    if (f.Flags & kSynchronousFile) {                               // one request at a time
        r->synchronous = true;
        if (++k.ptr<FileObject>(file)->LockCount > 0) k.dispatcher.wait(file + uint32_t(offsetof(FileObject, Lock)));
    }
    if (signal) k.dispatcher.reset_event(signal);
    k.dispatcher.reset_event(file + uint32_t(offsetof(FileObject, Event)));
    if (open->dismounts != r->node->volume->dismounts) return answer(*r, kStatusVolumeDismounted, 0);
    return kStatusSuccess;
}

NtStatus answer(Request& r, NtStatus status, uint32_t information) {
    const std::shared_ptr<Request> keep = r.shared_from_this();
    Kernel& k = r.k;
    r.status = status;
    r.information = information;
    if (uint32_t(status) < 0xC0000000) tell(r);
    release(r);
    ke::look(k);                                                    // an APC of the kernel's mode runs before the call returns
    k.processor().reschedule();
    return status;
}

NtStatus later(const std::shared_ptr<Request>& r, uint64_t nanoseconds) {
    Kernel& k = r->k;
    k.state<Requests>().pending.insert(r);
    k.processor().at(k.bridge.clock().stepped() ? k.processor().now() + nanoseconds : 0, [r] { conclude_later(*r); });
    return outcome(r);
}

NtStatus read_later(const std::shared_ptr<Request>& r, uint64_t offset, uint32_t bytes) {
    Kernel& k = r->k;
    r->reading = true;
    r->bytes.resize(bytes);
    if (k.bridge.clock().stepped()) {                               // now, and it ends after a time of its own
        r->io_result = nue_file_read_at(r->node->file, offset, r->bytes.data(), bytes, &r->io_bytes);
        return later(r, kSeek + kNanosecondsPerByte * bytes);
    }
    nue_io_desc d;
    NUE_STRUCT_INIT(&d);
    d.file = r->node->file;
    d.offset = offset;
    d.buffer = r->bytes.data();
    d.size = bytes;
    d.callback = arrived;
    d.userdata = r.get();
    k.state<Requests>().pending.insert(r);
    if (const nue_result started = nue_io_read_async(&d, &r->io); NUE_FAILED(started)) {
        k.state<Requests>().pending.erase(r);
        return answer(*r, status_of(started), 0);
    }
    return outcome(r);
}

void settle(Kernel& k, const Node& node) {
    for (const std::shared_ptr<Request>& r : k.state<Requests>().pending) if (r->node.get() == &node) host_done(*r);
}
bool there(Kernel& k, const std::vector<Piece>& pieces) {
    for (const Piece& p : pieces) {
        if (!p.bytes || k.memory().mapped(p.address, p.bytes)) continue;
        k.log_once("xboxkrnl: a file is read to or written from " + Kernel::hex(p.address) + ", where no memory is");
        return false;
    }
    return true;
}

void add_requests(Kernel& k) {
    Requests& all = k.state<Requests>();
    all.apc_free = k.bridge.exports().callback(&x86::host_function<&ApcFree>, "the end of an APC of io/");
    all.apc_drop = k.bridge.exports().callback(&x86::host_function<&ApcDrop>, "the rundown of an APC of io/");
    k.processor().on_end = [&k, before = std::move(k.processor().on_end)](Thread& t) {
        end_requests(k, t.kthread);
        if (before) before(t);
    };
}

}  // namespace nue::legacy::xbox::system::io
