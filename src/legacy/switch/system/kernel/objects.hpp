// What the kernel of a Switch title is made of, for the files of this module. Memory (memory/), threads and synchronization (threads/) and the table of system calls
// (svc.cpp) are written apart and meet here.
//
// Guest threads are host threads. Each runs guest code only while it holds one of three virtual cores; the best ready thread of a core has it, and it is taken away at
// system calls, at calls through pointers and in spin loops (A64Context::attention). One mutex guards the kernel's state (Threads::mutex()).
#pragma once
#include "nue_legacy/switch/bridge/service.hpp"
#include "nue_legacy/switch/system/system.hpp"

#include <map>
#include <memory>
#include <mutex>

namespace nue::legacy::nx::kernel {

inline constexpr Result kOk = 0, kInvalidSize = 0xCA01, kInvalidAddress = 0xCC01, kOutOfResource = 0xCE01, kOutOfMemory = 0xD001, kOutOfHandles = 0xD201, kInvalidMemoryState = 0xD401,
                        kInvalidPermission = 0xD801, kInvalidRegion = 0xDC01, kInvalidPriority = 0xE001, kInvalidCore = 0xE201, kInvalidHandle = 0xE401, kInvalidPointer = 0xE601,
                        kInvalidCombination = 0xE801, kTimedOut = 0xEA01, kCancelled = 0xEC01, kOutOfRange = 0xEE01, kInvalidEnum = 0xF001, kNotFound = 0xF201, kBusy = 0xF401,
                        kSessionClosed = 0xF601, kInvalidState = 0xFA01, kNotImplemented = 0x4201, kTerminationRequested = 0x7601, kLimitReached = 0x10801;

class Object : public std::enable_shared_from_this<Object> {
public:
    virtual ~Object() = default;
    virtual const char* kind() const = 0;
    virtual bool signaled() const { return false; }                                         // under Threads::mutex(). What svcWaitSynchronization looks at
};
using ObjectPtr = std::shared_ptr<Object>;

class Handles {                                 // the title's table; any thread
public:
    Handle open(ObjectPtr object);              // 0: full
    ObjectPtr find(Handle handle) const;        // not the pseudo handles
    template <class T> std::shared_ptr<T> find_as(Handle handle) const { return std::dynamic_pointer_cast<T>(find(handle)); }
    bool close(Handle handle);
private:
    mutable std::mutex mutex_;
    std::map<Handle, ObjectPtr> table_;
    uint32_t next_ = 1;
};

// ---- memory/
enum class MemoryState : uint32_t { Free, Io, Static, Code, CodeData, Heap, Shared, Alias, AliasCode, AliasCodeData, Ipc, Stack, ThreadLocal, Transferred, SharedTransferred, SharedCode,
                                    Inaccessible, NonSecureIpc, NonDeviceIpc, Kernel, GeneratedCode, CodeOut };
struct MemoryInfo { uint64_t address, bytes; uint32_t state, attribute, permission, ipc_count, device_count, padding; };
static_assert(sizeof(MemoryInfo) == 0x28);

class SharedMemoryObject final : public Object, public nx::Kernel::SharedMemory {
public:
    const char* kind() const override { return "shared memory"; }
    uint8_t* data() override { return mapped ? reinterpret_cast<uint8_t*>(uintptr_t(mapped)) : own.data(); }
    std::vector<uint8_t> own;                   // until the title maps it; then the bytes are there
    uint64_t mapped = 0;
    bool title_writes = false;
};
class TransferMemoryObject final : public Object {
public:
    const char* kind() const override { return "transfer memory"; }
    uint64_t address = 0, bytes = 0;
    uint32_t permission = 0;
};

class Memory {                                  // the address space: guest addresses are host addresses, below 2^39
public:
    static std::unique_ptr<Memory> create(const SystemConfig& config, const ProcessInfo& process, std::string* error);
    virtual ~Memory() = default;
    struct Region { uint64_t address = 0, bytes = 0; };
    virtual Region heap() const = 0;
    virtual Region alias() const = 0;
    virtual Region stack() const = 0;
    virtual Region space() const = 0;
    // For the loader and for thread-local regions: memory of the title at an address that the layer picks. Zeroed; 0 when there is none.
    virtual uint64_t allocate(uint64_t bytes, uint64_t align, MemoryState state, uint32_t permission) = 0;
    virtual void release(uint64_t address, uint64_t bytes) = 0;
    virtual void set(uint64_t address, uint64_t bytes, MemoryState state, uint32_t permission) = 0;

    virtual Result set_heap_size(uint64_t bytes, uint64_t& address) = 0;
    virtual Result set_permission(uint64_t address, uint64_t bytes, uint32_t permission) = 0;
    virtual Result set_attribute(uint64_t address, uint64_t bytes, uint32_t mask, uint32_t value) = 0;
    virtual Result map(uint64_t to, uint64_t from, uint64_t bytes) = 0;                     // svcMapMemory
    virtual Result unmap(uint64_t to, uint64_t from, uint64_t bytes) = 0;
    virtual Result map_physical(uint64_t address, uint64_t bytes) = 0;
    virtual Result unmap_physical(uint64_t address, uint64_t bytes) = 0;
    virtual Result map_shared(SharedMemoryObject& memory, uint64_t address, uint64_t bytes, uint32_t permission) = 0;
    virtual Result unmap_shared(SharedMemoryObject& memory, uint64_t address, uint64_t bytes) = 0;
    virtual MemoryInfo query(uint64_t address) = 0;
    virtual bool info(uint32_t id, uint64_t sub_id, uint64_t& value) = 0;                   // the ids of svcGetInfo that are about memory; false: another
};

// ---- threads/
class EventObject final : public Object {
public:
    const char* kind() const override { return "event"; }
    bool signaled() const override { return on; }
    bool on = false, clear_by_itself = false;
};
class EventEnd final : public Object {          // one of its two ends
public:
    EventEnd(std::shared_ptr<EventObject> e, bool writable) : event(std::move(e)), writable(writable) {}
    const char* kind() const override { return writable ? "writable event" : "readable event"; }
    bool signaled() const override { return event->on; }
    std::shared_ptr<EventObject> event;
    bool writable;
};
class SessionObject final : public Object {
public:
    explicit SessionObject(std::shared_ptr<Session> s) : session(std::move(s)) {}
    const char* kind() const override { return "session"; }
    std::shared_ptr<Session> session;
};

class ThreadObject : public Object {
public:
    const char* kind() const override { return "thread"; }
    bool signaled() const override { return ended; }
    arm::A64Context context;
    uint64_t id = 0, local = 0;                 // local: the address of its 0x200 bytes
    int32_t priority = 44, core = 0;
    uint64_t core_mask = 7;
    bool started = false, ended = false;
    std::string name;
};

class Threads {
public:
    static std::unique_ptr<Threads> create(Host& host, Memory& memory, Handles& handles, const SystemConfig& config);
    virtual ~Threads() = default;
    virtual std::mutex& mutex() = 0;
    virtual ThreadObject* current() = 0;
    virtual uint64_t ticks() = 0;

    virtual Result create_thread(uint64_t entry, uint64_t argument, uint64_t stack_top, int32_t priority, int32_t core, std::shared_ptr<ThreadObject>& thread) = 0;
    virtual Result start(ThreadObject& thread) = 0;
    [[noreturn]] virtual void exit() = 0;                                                   // throws A64ThreadEnd
    virtual Result sleep(int64_t nanoseconds) = 0;                                          // 0, -1, -2: the three ways to yield
    virtual Result set_priority(ThreadObject& thread, int32_t priority) = 0;
    virtual Result set_core_mask(ThreadObject& thread, int32_t core, uint64_t mask) = 0;
    virtual Result set_activity(ThreadObject& thread, bool paused) = 0;
    virtual Result wait(std::span<const ObjectPtr> objects, int64_t nanoseconds, int32_t& index) = 0;
    virtual void notify() = 0;                                                              // an object's state changed: waiters look again. With mutex() held
    virtual Result cancel_wait(ThreadObject& thread) = 0;
    virtual Result lock(Handle owner, uint64_t address, uint32_t tag) = 0;                  // svcArbitrateLock
    virtual Result unlock(uint64_t address) = 0;
    virtual Result wait_key(uint64_t mutex, uint64_t key, uint32_t tag, int64_t nanoseconds) = 0;
    virtual void signal_key(uint64_t key, int32_t count) = 0;
    virtual Result wait_address(uint64_t address, uint32_t type, uint64_t value, int64_t nanoseconds) = 0;
    virtual Result signal_address(uint64_t address, uint32_t type, uint32_t value, int32_t count) = 0;
    virtual void synchronize_preemption() = 0;                                              // svc 0x36
    virtual void blocking(const std::function<void()>& work) = 0;                           // gives the core away meanwhile
    // The end of the title: every guest thread is made to leave at its next chance and joined.
    virtual void end_all() = 0;

    // Coroutines of the title (nn::os fibers, an engine's own): a context and a host stack each, on the thread that switches to them.
    virtual uint64_t create_fiber(uint64_t entry, uint64_t argument, uint64_t stack_top) = 0;
    virtual void switch_fiber(uint64_t to) = 0;                                             // 0: the thread itself
    virtual void delete_fiber(uint64_t fiber) = 0;
};

// ---- svc.cpp: the kernel as the parts of the console see it (host.hpp), over the three.
class KernelCore : public nx::Kernel {
public:
    static std::unique_ptr<KernelCore> create(Host& host, const SystemConfig& config, const ProcessInfo& process, std::string* error);
    virtual Memory& memory() = 0;
    virtual Threads& threads() = 0;
    virtual Handles& handles() = 0;
    virtual void end_process(const std::string& why) = 0;                                   // svcExitProcess, svcBreak
    virtual bool ended() const = 0;
};

}  // namespace nue::legacy::nx::kernel
