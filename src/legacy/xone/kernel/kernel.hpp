// Inside of the layer's system: objects, handles, waits, threads. The functions a guest imports are declared in kernel/api.hpp.
#pragma once
#include "nue_legacy/xone/bridge.hpp"
#include "nue_legacy/xone/system.hpp"
#include "kernel/thread_clock.hpp"

#include "nue/core.h"
#include "nue/vm.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::xone::kernel {

using Handle = uint64_t;                                    // HANDLE: the guest sees it as a pointer
inline constexpr Handle kInvalidHandle = ~0ull;             // also the pseudo handle of the process
inline constexpr Handle kCurrentThread = ~0ull - 1;
inline constexpr uint32_t kInfinite = 0xFFFFFFFF;

enum Error : uint32_t {
    ERROR_SUCCESS_ = 0, ERROR_INVALID_FUNCTION_ = 1, ERROR_FILE_NOT_FOUND_ = 2, ERROR_PATH_NOT_FOUND_ = 3, ERROR_ACCESS_DENIED_ = 5, ERROR_INVALID_HANDLE_ = 6,
    ERROR_NOT_ENOUGH_MEMORY_ = 8, ERROR_NO_MORE_FILES_ = 18, ERROR_BAD_LENGTH_ = 24, ERROR_SHARING_VIOLATION_ = 32, ERROR_HANDLE_EOF_ = 38, ERROR_NOT_SUPPORTED_ = 50,
    ERROR_FILE_EXISTS_ = 80, ERROR_INVALID_PARAMETER_ = 87, ERROR_DISK_FULL_ = 112, ERROR_INSUFFICIENT_BUFFER_ = 122, ERROR_INVALID_NAME_ = 123, ERROR_MOD_NOT_FOUND_ = 126,
    ERROR_PROC_NOT_FOUND_ = 127, ERROR_NEGATIVE_SEEK_ = 131, ERROR_DIR_NOT_EMPTY_ = 145, ERROR_ALREADY_EXISTS_ = 183, ERROR_MORE_DATA_ = 234, WAIT_TIMEOUT_ = 258, ERROR_DIRECTORY_ = 267,
    ERROR_NOT_OWNER_ = 288, ERROR_TOO_MANY_POSTS_ = 298, ERROR_INVALID_ADDRESS_ = 487, ERROR_ABANDONED_WAIT_0_ = 735, ERROR_OPERATION_ABORTED_ = 995, ERROR_IO_INCOMPLETE_ = 996,
    ERROR_IO_PENDING_ = 997, ERROR_NOACCESS_ = 998, ERROR_INVALID_FLAGS_ = 1004, ERROR_NO_UNICODE_TRANSLATION_ = 1113, ERROR_ALREADY_FIBER_ = 1280, ERROR_ALREADY_THREAD_ = 1281, ERROR_NOT_FOUND_ = 1168,
};

// ---------------------------------------------------------------------------------------------------- objects
struct Thread;
struct Waiter;
struct WaitBlock { Waiter* waiter = nullptr; WaitBlock *previous = nullptr, *next = nullptr; uint32_t index = 0; };

enum class Kind : uint8_t { Event, Mutex, Semaphore, Thread, File, Find, CompletionPort, Socket };

class Object {
public:
    explicit Object(Kind kind) : kind(kind) {}
    virtual ~Object() = default;
    virtual void closed() {}                                // its last handle was closed (references may remain)
    const Kind kind;
    std::atomic<uint32_t> references{1};
    std::atomic<uint32_t> handles{0};
    std::u16string name;
};

// Everything that can be waited for. ready, take and the lists are used with dispatcher() locked.
class Waitable : public Object {
public:
    using Object::Object;
    virtual bool ready(const Thread* thread) const = 0;
    virtual bool take(Thread*) { return false; }            // the wait is satisfied; returns true when it was abandoned (mutexes)
    WaitBlock *first = nullptr, *last = nullptr;
};

template <class T> class Ref {
public:
    Ref() = default;
    static Ref adopt(T* p) { Ref r; r.p_ = p; return r; }
    explicit Ref(T* p) : p_(p) { if (p_) p_->references.fetch_add(1, std::memory_order_relaxed); }
    Ref(const Ref& o) : Ref(o.p_) {}
    Ref(Ref&& o) noexcept : p_(std::exchange(o.p_, nullptr)) {}
    template <class U> Ref(const Ref<U>& o) : Ref(static_cast<T*>(o.get())) {}
    Ref& operator=(Ref o) noexcept { std::swap(p_, o.p_); return *this; }
    ~Ref() { if (p_ && p_->references.fetch_sub(1, std::memory_order_acq_rel) == 1) delete p_; }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    T& operator*() const { return *p_; }
    explicit operator bool() const { return p_ != nullptr; }
private:
    T* p_ = nullptr;
};

void set_last_error(uint32_t error);

// ---- Handle table. Values are multiples of 4, as in Windows, and carry a generation: a closed handle stays invalid until its slot has been used 4,096 times.
Handle open_handle(Ref<Object> object);                     // 0 when there is no memory
Ref<Object> find_object(Handle handle);                     // not the pseudo handles
bool close_handle(Handle handle);
template <class T> Ref<T> find(Handle handle, Kind kind) {  // sets ERROR_INVALID_HANDLE
    Ref<Object> o = find_object(handle);
    if (!o || o->kind != kind) { set_last_error(ERROR_INVALID_HANDLE_); return {}; }
    return Ref<T>(static_cast<T*>(o.get()));
}
Ref<Waitable> find_waitable(Handle handle);                 // also the pseudo handle of the thread; sets ERROR_INVALID_HANDLE
uint32_t handle_count();

// ---- Named objects (case sensitive, as in Windows)
std::mutex& names_mutex();
Object* find_name(const std::u16string& name);              // with names_mutex locked
void add_name(Object* object);                              // with names_mutex locked; object->name is set
void forget_name(Object* object);

// ---------------------------------------------------------------------------------------------------- waits
// One lock for every object that can be waited for, as in Windows' own kernel: a wait for several objects is then exact.
std::mutex& dispatcher();
void wake(Waitable& object);                                // the object's state changed; dispatcher() locked
inline constexpr uint32_t kWaitAbandoned = 0x80, kWaitTimeout = 258, kWaitFailed = 0xFFFFFFFF;
uint32_t wait(Waitable* const* objects, uint32_t count, bool all, uint32_t milliseconds);     // WAIT_OBJECT_0 + n, WAIT_ABANDONED_0 + n or WAIT_TIMEOUT

class Event final : public Waitable {
public:
    Event(bool manual, bool set) : Waitable(Kind::Event), manual(manual), set(set) {}
    ~Event() override { forget_name(this); }
    bool ready(const Thread*) const override { return set; }
    bool take(Thread*) override { if (!manual) set = false; return false; }
    const bool manual;
    bool set;
};
void set_event(Event& event);
void reset_event(Event& event);

// ---------------------------------------------------------------------------------------------------- threads
// The parts of Windows' thread block that programs read directly (public headers and the compiler's own code).
struct Teb {
    uint64_t exception_list, stack_base, stack_limit, subsystem, fiber_data, arbitrary, self, environment, process_id, thread_id, rpc, tls_pointer, peb;
    uint32_t last_error, critical_sections;
    uint8_t gap[0x1480 - 0x70];
    uint64_t tls_slots[64];                                 // 0x1480
    uint8_t gap2[0x1780 - 0x1680];
    uint64_t tls_expansion;                                 // 0x1780
};
static_assert(offsetof(Teb, self) == 0x30 && offsetof(Teb, tls_pointer) == 0x58 && offsetof(Teb, last_error) == 0x68 && offsetof(Teb, tls_slots) == 0x1480 && offsetof(Teb, tls_expansion) == 0x1780);

struct GuestStack { nue_vm_region region = 0; uint64_t limit = 0, base = 0; };         // limit: lowest usable address; base: one past the highest
bool create_stack(uint64_t bytes, GuestStack& out);
void destroy_stack(GuestStack& stack);

struct HostFiber;                                           // kernel/fiber_switch.*
struct Fiber {
    uint64_t data = 0;                                      // first: GetFiberData reads it through the TEB
    X64Context* context = nullptr;
    GuestStack stack;
    uint64_t start = 0;
    HostFiber* host = nullptr;
    bool converted = false;                                 // made from a thread: the stack and the context are the thread's
    bool finished = false;
};

struct Waiter {
    Thread* thread = nullptr;
    Waitable* const* objects = nullptr;
    WaitBlock* blocks = nullptr;
    uint32_t count = 0;
    bool all = false, done = false;
    uint32_t result = 0;
};

inline constexpr unsigned kTlsSlots = 64 + 1024;
struct Thread final : public Waitable {
    Thread();
    ~Thread() override;
    bool ready(const Thread*) const override { return finished; }

    Teb* teb = nullptr;
    X64Context* context = nullptr;                          // of the thread itself; the running one is `running`
    X64Context* running = nullptr;                          // of the present fiber
    Fiber* fiber = nullptr;                                 // null until ConvertThreadToFiber
    Fiber* first_fiber = nullptr;                           // the one ConvertThreadToFiber made
    GuestStack stack;
    std::vector<uint8_t> teb_memory, context_memory;
    std::vector<void*> tls_blocks;                          // one per module with thread-local storage, by its index
    std::vector<uint64_t> tls_table;                        // what the TEB points to
    std::unique_ptr<uint64_t[]> tls_expansion;

    uint32_t id = 0;
    uint64_t start = 0, parameter = 0;
    nue_thread host = 0;                                    // 0 for a host thread that attached itself
    bool attached = false;
    std::atomic<bool> finished{false};
    uint32_t exit_code = 259;                               // STILL_ACTIVE
    int32_t priority = 0;
    uint64_t affinity = 0;
    int64_t created_ns = 0, ended_ns = 0;
    ThreadClock clock;
    nue_semaphore park = 0;
    std::atomic<int32_t> suspended{0};
    int64_t yields_since_ns = 0, yielded_ns = 0;            // the present run of yields and its last one (give_way); of the thread itself
    nue_semaphore resume = 0;
    std::list<class Mutex*> owned;                          // dispatcher() locked
};
Thread& self();                                             // attaches a host thread the first time
Thread* self_or_null();
Thread& attach_thread(uint64_t stack_bytes);                // the same, with a stack of this size
void prepare_context(const Thread& thread, X64Context& c, const GuestStack& stack);
void abandon_mutexes(Thread& thread, std::vector<Ref<Object>>& drop);    // dispatcher() locked; empty `drop` after unlocking
[[noreturn]] void exit_thread(uint32_t code);
[[noreturn]] void leave_through_first_fiber(Thread& thread, uint32_t code);
void DeleteThreadFiber(Thread& thread);                     // the thread stops being a fiber
uint64_t process_affinity();
void checkpoint_slow(Thread& thread);
inline void checkpoint(Thread& thread) { if (thread.suspended.load(std::memory_order_relaxed) > 0) [[unlikely]] checkpoint_slow(thread); }   // where SuspendThread takes effect
void set_last_error(uint32_t error);
uint32_t last_error();
inline bool fail(uint32_t error) { set_last_error(error); return false; }

// Modules with thread-local storage (loader). Returns the index; every live thread gets its block.
uint32_t add_tls_module(const void* data, uint64_t bytes, uint64_t zeros, uint64_t alignment);
// Called on every new guest thread before its start function and after it, for the modules' entry points.
using ThreadNotification = void (*)(X64Context& c, bool starting);
void set_thread_notification(ThreadNotification notification);
void set_process_image(uint64_t base);                      // PEB.ImageBaseAddress

struct ThreadExit { uint32_t code; };                       // thrown by ExitThread through the recompiled functions

// ---------------------------------------------------------------------------------------------------- memory
uint64_t round_up(uint64_t value, uint64_t to);
// The layer has given the title memory that is not from VirtualAlloc: hold_memory finds it there, whoever had the addresses before.
void taken_again(const void* memory, uint64_t bytes);

// ---------------------------------------------------------------------------------------------------- text
std::string utf8(const char16_t* text, size_t length);
inline std::string utf8(const char16_t* text) { size_t n = 0; while (text[n]) ++n; return utf8(text, n); }
std::u16string utf16(const char* text, size_t length);
inline std::u16string utf16(const std::string& text) { return utf16(text.data(), text.size()); }

// ---------------------------------------------------------------------------------------------------- overlapped operations (kernel/completion.hpp)
class CompletionPort;
void post_completion(CompletionPort& port, uint32_t bytes, uint64_t key, void* overlapped, uint32_t error);
struct Overlapped { uint64_t internal, internal_high; union { struct { uint32_t offset, offset_high; }; uint64_t pointer; }; Handle event; };
static_assert(sizeof(Overlapped) == 32);
// Work that ends in an OVERLAPPED: runs on one of the layer's worker threads.
void run_async(std::function<void()> work);

}  // namespace nue::legacy::xone::kernel
