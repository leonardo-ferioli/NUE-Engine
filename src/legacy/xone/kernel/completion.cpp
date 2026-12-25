#include "kernel/completion.hpp"
#include "kernel/api.hpp"

#include <algorithm>
#include <condition_variable>
#include <thread>

namespace nue::legacy::xone::kernel {
namespace {

struct { uint32_t error; uint32_t status; } constexpr kStatus[] = {
    {0, 0}, {ERROR_HANDLE_EOF_, 0xC0000011}, {ERROR_OPERATION_ABORTED_, 0xC0000120}, {ERROR_ACCESS_DENIED_, 0xC0000022}, {ERROR_DISK_FULL_, 0xC000007F}, {ERROR_INVALID_PARAMETER_, 0xC000000D},
    {ERROR_NOT_ENOUGH_MEMORY_, 0xC0000017}, {ERROR_NOACCESS_, 0xC0000005}, {1117 /* ERROR_IO_DEVICE */, 0xC0000185}, {ERROR_MORE_DATA_, 0x80000005}, {64 /* ERROR_NETNAME_DELETED */, 0xC000020D},
    {1225 /* ERROR_CONNECTION_REFUSED */, 0xC0000236}, {1231 /* ERROR_NETWORK_UNREACHABLE */, 0xC000023C}, {1232 /* ERROR_HOST_UNREACHABLE */, 0xC000023D}, {121 /* ERROR_SEM_TIMEOUT */, 0xC00000B5}};

struct Workers {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::function<void()>> work;
    uint32_t threads = 0, idle = 0;
};
Workers& workers() { static auto* w = new Workers; return *w; }     // the threads live as long as the process
void worker() {
    Workers& w = workers();
    nue_thread_set_current_name("guest i/o");
    std::unique_lock lock(w.mutex);
    for (;;) {
        ++w.idle;
        w.wake.wait(lock, [&] { return !w.work.empty(); });
        --w.idle;
        auto job = std::move(w.work.front());
        w.work.pop_front();
        lock.unlock();
        job();
        job = nullptr;
        lock.lock();
    }
}

}  // namespace

void run_async(std::function<void()> job) {
    Workers& w = workers();
    std::lock_guard lock(w.mutex);
    w.work.push_back(std::move(job));
    if (w.work.size() > w.idle && w.threads < std::max(configuration().io_threads, 1u)) { ++w.threads; std::thread(worker).detach(); }
    w.wake.notify_one();
}

uint64_t status_of(uint32_t error) {
    for (const auto& s : kStatus) if (s.error == error) return s.status;
    return 0xC0070000ull | (error & 0xFFFF);                // NTSTATUS_FROM_WIN32
}
uint32_t error_of(uint64_t status) {
    for (const auto& s : kStatus) if (s.status == uint32_t(status)) return s.error;
    return uint32_t(status) & 0xFFFF;
}

// ---------------------------------------------------------------------------------------------------- ports
static void queue(CompletionPort& port, const CompletionPort::Packet& packet) {        // dispatcher() locked
    if (port.sleepers.empty()) { port.packets.push_back(packet); return; }
    CompletionPort::Sleeper* s = port.sleepers.back();
    port.sleepers.pop_back();
    s->packet = packet;
    s->done = true;
    nue_semaphore_post(s->thread->park);
}
void post_completion(CompletionPort& port, uint32_t bytes, uint64_t key, void* overlapped, uint32_t error) {
    std::lock_guard lock(dispatcher());
    queue(port, {bytes, key, overlapped, error});
}
void CompletionPort::closed() {
    std::lock_guard lock(dispatcher());
    for (Sleeper* s : sleepers) { s->done = s->abandoned = true; nue_semaphore_post(s->thread->park); }
    sleepers.clear();
}

Handle CreateIoCompletionPort(Handle file, Handle existing, uint64_t key, uint32_t) {
    Ref<CompletionPort> port;
    if (existing) { port = find<CompletionPort>(existing, Kind::CompletionPort); if (!port) return 0; }
    Ref<IoObject> io;
    if (file != kInvalidHandle) {
        const Ref<Object> object = find_object(file);
        if (!object || (object->kind != Kind::File && object->kind != Kind::Socket)) { set_last_error(ERROR_INVALID_HANDLE_); return 0; }
        io = Ref<IoObject>(static_cast<IoObject*>(object.get()));
    } else if (existing) { set_last_error(ERROR_INVALID_PARAMETER_); return 0; }
    Handle handle = existing;
    if (!port) {
        port = Ref<CompletionPort>::adopt(new CompletionPort);
        handle = open_handle(port);
        if (!handle) { set_last_error(ERROR_NOT_ENOUGH_MEMORY_); return 0; }
    }
    if (io) {
        std::unique_lock lock(dispatcher());
        if (io->port) { lock.unlock(); if (!existing) close_handle(handle); set_last_error(ERROR_INVALID_PARAMETER_); return 0; }
        io->port = port;
        io->key = key;
    }
    return handle;
}

Bool GetQueuedCompletionStatus(Handle handle, uint32_t* bytes, uint64_t* key, void** overlapped, uint32_t milliseconds) {
    const auto port = find<CompletionPort>(handle, Kind::CompletionPort);
    if (!port) { if (overlapped) *overlapped = nullptr; return 0; }
    Thread& thread = self();
    checkpoint(thread);
    CompletionPort::Sleeper sleeper{&thread, {}};
    {
        std::lock_guard lock(dispatcher());
        if (!port->packets.empty()) { sleeper.packet = port->packets.front(); port->packets.pop_front(); sleeper.done = true; }
        else if (milliseconds) port->sleepers.push_back(&sleeper);
    }
    if (!sleeper.done && milliseconds && nue_semaphore_wait(thread.park, milliseconds == kInfinite ? -1 : int64_t(milliseconds) * 1'000'000) != NUE_OK) {
        bool done;
        {
            std::lock_guard lock(dispatcher());
            done = sleeper.done;
            if (!done) port->sleepers.erase(std::find(port->sleepers.begin(), port->sleepers.end(), &sleeper));
        }
        if (done) nue_semaphore_wait(thread.park, -1);      // served at the last moment
    }
    checkpoint(thread);
    if (!sleeper.done || sleeper.abandoned) { *overlapped = nullptr; return fail(sleeper.done ? ERROR_ABANDONED_WAIT_0_ : WAIT_TIMEOUT_); }
    *bytes = sleeper.packet.bytes;
    *key = sleeper.packet.key;
    *overlapped = sleeper.packet.overlapped;
    return sleeper.packet.error ? fail(sleeper.packet.error) : 1;
}

Bool PostQueuedCompletionStatus(Handle handle, uint32_t bytes, uint64_t key, void* overlapped) {
    const auto port = find<CompletionPort>(handle, Kind::CompletionPort);
    if (!port) return 0;
    post_completion(*port, bytes, key, overlapped, 0);
    return 1;
}

// ---------------------------------------------------------------------------------------------------- overlapped operations
static std::atomic<uint64_t>& status_word(Overlapped& o) { return reinterpret_cast<std::atomic<uint64_t>&>(o.internal); }        // the guest waits for it to change
void begin_io(IoObject& object, Overlapped& o) {
    o.internal_high = 0;
    status_word(o).store(kStatusPending, std::memory_order_release);
    const Handle event = o.event & ~Handle(1);              // an odd handle: "do not use the completion port for this one"
    if (event) { if (const Ref<Object> e = find_object(event); e && e->kind == Kind::Event) reset_event(static_cast<Event&>(*e)); }
    std::lock_guard lock(dispatcher());
    object.signaled = false;
}
void end_io(IoObject& object, Overlapped& o, uint32_t error, uint32_t bytes) {
    const Handle handle = o.event;
    const Ref<Object> event = handle & ~Handle(1) ? find_object(handle & ~Handle(1)) : Ref<Object>();
    o.internal_high = bytes;
    status_word(o).store(status_of(error), std::memory_order_release);
    // From here on the guest may reuse `o`.
    std::lock_guard lock(dispatcher());
    object.signaled = true;
    wake(object);
    if (event && event->kind == Kind::Event) { auto& e = static_cast<Event&>(*event); e.set = true; wake(e); }
    if (object.port && !(handle & 1)) queue(*object.port, {bytes, object.key, &o, error});
}

Bool GetOverlappedResultEx(Handle file, Overlapped* o, uint32_t* bytes, uint32_t milliseconds, Bool alertable) {
    uint64_t status = status_word(*o).load(std::memory_order_acquire);
    if (status == kStatusPending) {
        if (!milliseconds) return fail(ERROR_IO_INCOMPLETE_);
        const uint32_t waited = WaitForSingleObjectEx(o->event & ~Handle(1) ? o->event & ~Handle(1) : file, milliseconds, alertable);
        if (waited == kWaitTimeout) return fail(WAIT_TIMEOUT_);
        if (waited) return 0;
        status = status_word(*o).load(std::memory_order_acquire);
    }
    *bytes = uint32_t(o->internal_high);
    const uint32_t error = error_of(status);
    return error ? fail(error) : 1;
}
Bool GetOverlappedResult(Handle file, Overlapped* o, uint32_t* bytes, Bool wait) { return GetOverlappedResultEx(file, o, bytes, wait ? kInfinite : 0, 0); }

}  // namespace nue::legacy::xone::kernel
