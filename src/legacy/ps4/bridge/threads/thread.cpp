// Guest threads (thread.hpp). The control block sits at the end of a block of memory whose lower part holds the thread-local storage of every image, at fixed
// distances below it.
#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <vector>

namespace nue::legacy::ps4 {

struct Thread::Impl {
    X64Context own{};                    // the thread's registers; Thread::context points here unless a fiber runs
    ThreadDesc desc;
    void (*ended)(Thread&, uint64_t) = nullptr;
    uint8_t* block = nullptr;            // thread-local storage and, at the end, the Tcb
    uint64_t block_bytes = 0;
    std::vector<uint64_t> dtv;
    std::vector<void*> late;             // blocks of images that came later and did not fit
    bool own_stack = false;
};

namespace {

constexpr uint64_t kRoomForLater = 64 << 10;           // for images loaded while the thread runs
constexpr size_t kMaxTlsModules = 512;                 // the guest reads the table without a lock: it never moves

struct TlsImage { const void* data; uint64_t file_bytes, memory_bytes, alignment, offset; };
struct Registry {
    std::mutex mutex;
    std::vector<Thread*> threads;
    std::vector<TlsImage> images;                      // [module - 1]
    uint64_t tls_bytes = 0;
    uint32_t next_id = 1;
};
Registry& registry() { static auto* r = new Registry; return *r; }

uint64_t round_up(uint64_t v, uint64_t to) { return (v + to - 1) / to * to; }

void add_block(Thread& t, uint32_t module) {           // with the registry locked
    const TlsImage& image = registry().images[module - 1];
    Thread::Impl& i = *t.impl;
    uint8_t* to;
    if (image.offset <= i.block_bytes - sizeof(Tcb)) to = reinterpret_cast<uint8_t*>(t.tcb) - image.offset;
    else { to = static_cast<uint8_t*>(nue_alloc(size_t(std::max<uint64_t>(image.memory_bytes, 1)), size_t(std::max<uint64_t>(image.alignment, 16)))); i.late.push_back(to); }
    if (!to) x64::fatal("ps4: no memory for thread-local storage");
    std::memcpy(to, image.data, size_t(image.file_bytes));
    std::memset(to + image.file_bytes, 0, size_t(image.memory_bytes - image.file_bytes));
    i.dtv[1 + module] = reinterpret_cast<uint64_t>(to);
    i.dtv[1] = module;
    ++i.dtv[0];
}

bool prepare(Thread& t, const ThreadDesc& desc) {
    Registry& r = registry();
    Thread::Impl& i = *t.impl;
    i.desc = desc;
    std::snprintf(t.name, sizeof t.name, "%s", desc.name ? desc.name : "");
    t.owner = desc.owner;
    const uint64_t bytes = round_up(std::max<uint64_t>(desc.stack_bytes, 16 << 10), kPage);
    if (desc.stack) { t.stack_low = reinterpret_cast<uint64_t>(desc.stack); t.stack_high = t.stack_low + desc.stack_bytes; }
    else {
        const uint64_t at = reserve_range(0, bytes + kPage, kPage, false);          // the page below stays without memory: an overflow stops there
        if (!at) return false;
        if (!commit_pages(at + kPage, bytes, kCpuRead | kCpuWrite)) { release_range(at, bytes + kPage); return false; }
        t.stack_low = at + kPage;
        t.stack_high = t.stack_low + bytes;
        i.own_stack = true;
    }
    std::lock_guard lock(r.mutex);
    i.block_bytes = round_up(r.tls_bytes + kRoomForLater, 64) + sizeof(Tcb);
    i.block = static_cast<uint8_t*>(nue_alloc(size_t(i.block_bytes), 4096));
    if (!i.block) return false;
    std::memset(i.block, 0, size_t(i.block_bytes));
    t.tcb = reinterpret_cast<Tcb*>(i.block + i.block_bytes - sizeof(Tcb));
    i.dtv.assign(2 + kMaxTlsModules, 0);
    *t.tcb = Tcb{};
    t.tcb->self = t.tcb;
    t.tcb->dtv = i.dtv.data();
    t.tcb->canary = 0x5A3C7E1942D8B600ull ^ reinterpret_cast<uint64_t>(t.tcb);       // the lowest byte is zero, as a string cannot copy it
    t.tcb->canary &= ~0xFFull;
    t.id = r.next_id++;
    for (uint32_t m = 1; m <= r.images.size(); ++m) add_block(t, m);
    r.threads.push_back(&t);
    x64::reset_context(x64::Abi::SysV, i.own, (t.stack_high & ~uint64_t(15)) - 64);
    i.own.fs_base = reinterpret_cast<uint64_t>(t.tcb);
    i.own.owner = &t;
    t.context = &i.own;
    return true;
}

void finish(Thread& t) {
    Registry& r = registry();
    Thread::Impl& i = *t.impl;
    {
        std::lock_guard lock(r.mutex);
        r.threads.erase(std::remove(r.threads.begin(), r.threads.end(), &t), r.threads.end());
    }
    for (void* p : i.late) nue_free(p);
    if (i.block) nue_free(i.block);
    i.block = nullptr;
    if (i.own_stack) release_range(t.stack_low - kPage, t.stack_high - t.stack_low + kPage);
    i.own_stack = false;
}

thread_local struct Current {
    Thread* thread = nullptr;
    bool attached = false;
    ~Current() { if (thread && attached) { finish(*thread); delete thread; } }        // a host thread that had attached itself ends
} t_current;

int32_t NUE_CALL thread_main(void* p) {
    Thread* t = static_cast<Thread*>(p);
    t_current.thread = t;
    uint64_t value = 0;
    {
        const x64::HostFloatMode host_mode;
        x64::apply_mxcsr(t->context->mxcsr);
        try { value = call_guest<uint64_t>(*t->context, t->impl->desc.entry, t->impl->desc.argument); }
        catch (const ThreadExit& e) { value = e.value; }
        catch (const X64Resume& e) { char where[96]; x64::fatal("ps4: execution was to go on at %s, which no function that is running has", x64::describe(e.target, where, sizeof where)); }
        try { if (t->impl->ended) t->impl->ended(*t, value); } catch (const ThreadExit&) {}
    }
    t_current.thread = nullptr;
    nue_thread_detach(t->host);
    finish(*t);
    delete t;
    return 0;
}

}  // namespace

Thread::Thread() : impl(std::make_unique<Impl>()) {}
Thread::~Thread() = default;

Thread* current_thread_or_null() { return t_current.thread; }
#if defined(__clang__) || defined(__GNUC__)
__attribute__((noinline))                              // a fiber may go on in another host thread: the address of a thread_local must not be remembered
#endif
Thread& current_thread() {
    if (t_current.thread) return *t_current.thread;
    auto* t = new Thread;
    ThreadDesc desc;
    desc.name = "host";
    desc.stack_bytes = 1 << 20;
    if (!prepare(*t, desc)) x64::fatal("ps4: no memory for the guest stack of a host thread");
    t_current.attached = true;
    t_current.thread = t;
    return *t;
}
X64Context& current() { return *current_thread().context; }

bool start_thread(const ThreadDesc& desc, void (*ready)(Thread&), void (*ended)(Thread&, uint64_t)) {
    auto* t = new Thread;
    t->impl->ended = ended;
    if (!prepare(*t, desc)) { finish(*t); delete t; return false; }
    nue_thread_desc d{};
    d.struct_size = sizeof d;
    d.name = t->name;
    d.priority = desc.priority;
    // The frames of the recompiled functions, and of the layer's functions on top, are on the host's stack.
    d.stack_size = uint32_t(desc.host_stack_bytes ? desc.host_stack_bytes : std::min<uint64_t>((t->stack_high - t->stack_low) * 2 + (1 << 20), 256 << 20));
    static std::mutex starting;                        // the new thread waits here until its creator has written `host` and called `ready`
    std::lock_guard lock(starting);
    const auto main = [](void* p) -> int32_t { { std::lock_guard wait(starting); } return thread_main(p); };
    if (nue_thread_create(&d, main, t, &t->host) != NUE_OK) { t->host = 0; finish(*t); delete t; return false; }
    if (ready) ready(*t);
    return true;
}

void exit_thread(uint64_t value) { throw ThreadExit{value}; }

uint32_t add_tls_image(const void* initialised, uint64_t file_bytes, uint64_t memory_bytes, uint64_t alignment) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    if (r.images.size() == kMaxTlsModules) x64::fatal("ps4: too many images with thread-local storage");
    alignment = std::max<uint64_t>(alignment, 1);
    r.tls_bytes = round_up(r.tls_bytes + memory_bytes, alignment);
    r.images.push_back({initialised, std::min(file_bytes, memory_bytes), memory_bytes, alignment, r.tls_bytes});
    for (Thread* t : r.threads) add_block(*t, uint32_t(r.images.size()));
    return uint32_t(r.images.size());
}
uint64_t tls_offset(uint32_t module) { Registry& r = registry(); std::lock_guard lock(r.mutex); return module && module <= r.images.size() ? r.images[module - 1].offset : 0; }
void* tls_address(uint32_t module, uint64_t offset) {
    const Tcb& tcb = *current_thread().tcb;
    if (!module || module > tcb.dtv[1]) x64::fatal("ps4: thread-local storage of module %u, which does not exist", module);
    return reinterpret_cast<void*>(static_cast<uintptr_t>(tcb.dtv[1 + module] + offset));
}

}  // namespace nue::legacy::ps4
