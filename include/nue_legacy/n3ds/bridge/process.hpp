// A Nintendo 3DS process around recompiled code: its address space, and guest threads that run one at a time.
//
// Every guest thread has a context and a host stack of its own (arm/fiber.hpp). Who runs is the kernel's decision: it switches at system calls and when the budget of a
// loop is spent. All of them run on the host thread that calls into the system module, so guest memory needs no locks and a run is the same every time.
#pragma once
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/n3ds/loader/title.hpp"
#include "nue_legacy/n3ds/parts.hpp"

namespace nue::legacy::n3ds {

// Permissions and states as svcQueryMemory gives them.
enum : uint32_t { kRead = 1, kWrite = 2, kExecute = 4 };
enum class MemoryState : uint32_t { Free, Reserved, Io, Static, Code, Private, Shared, Continuous, Aliased, Alias, AliasCode, Locked };
struct Region { uint32_t address = 0, bytes = 0, permission = 0; MemoryState state = MemoryState::Free; };

inline constexpr uint32_t kCodeAddress = 0x00100000, kHeapAddress = 0x08000000, kStackEnd = 0x10000000, kSharedAddress = 0x10000000, kOldLinear = 0x14000000, kVram = 0x1F000000,
                          kDspMemory = 0x1FF00000, kConfigPage = 0x1FF80000, kSharedPage = 0x1FF81000, kThreadPages = 0x1FF82000, kNewLinear = 0x30000000;
inline constexpr uint32_t kThreadLocalBytes = 0x200, kCommandBuffer = 0x80, kStaticBuffers = 0x180;

class GuestThread {
public:
    virtual ~GuestThread() = default;
    arm::A32Context& context() { return *context_; }
    uint32_t local() const { return local_; }                                               // the guest address of its thread-local storage
    void* owner = nullptr;                      // the kernel's thread object
protected:
    arm::A32Context* context_ = nullptr;
    uint32_t local_ = 0;
};

// What the bridge asks of the kernel. Called on the fiber of the guest thread, with the context complete.
class Kernel {
public:
    virtual ~Kernel() = default;
    virtual void svc(GuestThread& thread, uint32_t number) = 0;                             // registers as the kernel sees them: research notes, 6.1
    virtual void tick(GuestThread& thread) = 0;                                             // the budget is spent: refill it, let time pass, perhaps switch
    virtual void ended(GuestThread& thread) = 0;                                            // its first function returned. Does not return: switch away for good
};

struct ProcessConfig {
    uint32_t application_bytes = 0;             // 0: what the title's system mode says
    bool new_3ds = false;
    size_t stack_bytes = 1u << 20;              // of a host stack; the main thread gets four times that
};

class Process : public PhysicalMemory {
public:
    // The title's segments, bss and main stack are in place afterwards, and the two system pages are there, empty. Null with a sentence when it does not fit.
    static std::unique_ptr<Process> create(const Title& title, const ProcessConfig& config, Kernel& kernel, std::string* error);
    ~Process() override = default;

    virtual uint8_t* base() = 0;
    virtual ArenaMemory& arena() = 0;
    virtual arm::A32Code& code() = 0;
    virtual void attach(const arm::A32Module& module) = 0;                                  // the title's own: refused when its code_hash is not that of the title
    // A CRO at the address where the game put it.
    virtual void attach_module(const arm::A32Module& module, uint32_t address) = 0;
    virtual void detach_module(const arm::A32Module& module) = 0;

    template <class T> T* at(uint32_t address, uint32_t count = 1) { return reinterpret_cast<T*>(pointer(address, uint32_t(sizeof(T)) * count)); }      // null: not mapped
    virtual uint8_t* pointer(uint32_t address, uint32_t bytes) = 0;
    virtual uint32_t linear_base() const = 0;   // kOldLinear or kNewLinear
    virtual uint32_t to_physical(uint32_t address) const = 0;                               // 0: not in VRAM, the linear heap or DSP memory
    virtual uint32_t to_virtual(uint32_t physical) const = 0;
    virtual uint32_t application_bytes() const = 0;

    // The regions that svcQueryMemory reports. map() commits and clears; the caller has checked what the kernel checks.
    virtual bool map(uint32_t address, uint32_t bytes, uint32_t permission, MemoryState state) = 0;
    virtual void unmap(uint32_t address, uint32_t bytes) = 0;
    virtual void protect(uint32_t address, uint32_t bytes, uint32_t permission) = 0;
    virtual Region query(uint32_t address) = 0;
    virtual uint32_t used_bytes() const = 0;    // of the application's region

    // `entry` with bit 0 for Thumb. The new thread's first run begins when somebody switches to it.
    virtual GuestThread* create_thread(uint32_t entry, uint32_t argument, uint32_t stack_top, bool main) = 0;
    virtual void destroy_thread(GuestThread* thread) = 0;                                   // not the running one
    // From the host to the guest and back: enter() returns when somebody calls leave_guest(). From guest to guest: switch_to() returns when somebody switches back.
    virtual void enter(GuestThread* thread) = 0;
    virtual void switch_to(GuestThread* thread) = 0;
    virtual void leave_guest() = 0;
    virtual GuestThread* running() = 0;         // null: the host
};

}  // namespace nue::legacy::n3ds
