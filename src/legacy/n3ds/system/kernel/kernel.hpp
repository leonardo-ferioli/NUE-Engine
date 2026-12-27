// The kernel's objects and its scheduler, for the services of this module. Everything runs on one host thread (n3ds/bridge/process.hpp), so nothing here locks.
#pragma once
#include "nue_legacy/n3ds/system/system.hpp"

#include <list>
#include <memory>

namespace nue::legacy::n3ds::kernel {

// Results: description | module << 10 | summary << 21 | level << 27. 0 is success; negative as a signed number is a failure.
using Result = uint32_t;
constexpr Result result(uint32_t level, uint32_t summary, uint32_t module, uint32_t description) { return level << 27 | summary << 21 | module << 10 | description; }
inline constexpr Result kOk = 0, kTimeout = 0x09401BFE, kInvalidHandle = 0xD8E007F7, kInvalidCombination = 0xE0E01BEE, kInvalidAddress = 0xE0E01BF5, kMisalignedAddress = 0xE0E01BF1,
                        kMisalignedSize = 0xE0E01BF2, kInvalidSize = 0xE0E01BFD, kInvalidEnum = 0xD8E007ED, kOutOfMemory = 0xD86007F3, kInvalidPointer = 0xD8E007F6, kNotFound = 0xD88007FA,
                        kPortNameTooLong = 0xE0E0181E, kSessionClosed = 0xC920181A;
using Handle = uint32_t;
inline constexpr Handle kCurrentThread = 0xFFFF8000, kCurrentProcess = 0xFFFF8001;
enum class Reset : uint32_t { OneShot, Sticky, Pulse };                                     // who is woken by an event or a timer, and when it goes out

class Thread;

class Object : public std::enable_shared_from_this<Object> {
public:
    virtual ~Object() = default;
    virtual const char* kind() const = 0;
    // Things that a thread can wait for: `ready` when it need not wait, `take` when it got it.
    virtual bool waitable() const { return false; }
    virtual bool ready(Thread&) { return false; }
    virtual void take(Thread&) {}
    std::list<Thread*> waiting;                 // in the order of priority, then of arrival
};
using ObjectPtr = std::shared_ptr<Object>;

class Event : public Object {
public:
    explicit Event(Reset r) : reset(r) {}
    const char* kind() const override { return "event"; }
    bool waitable() const override { return true; }
    bool ready(Thread&) override { return signaled; }
    void take(Thread&) override { if (reset != Reset::Sticky) signaled = false; }
    Reset reset;
    bool signaled = false;
};
class Semaphore : public Object {
public:
    Semaphore(int32_t initial, int32_t maximum) : count(initial), most(maximum) {}
    const char* kind() const override { return "semaphore"; }
    bool waitable() const override { return true; }
    bool ready(Thread&) override { return count > 0; }
    void take(Thread&) override { --count; }
    int32_t count, most;
};
class Mutex : public Object {                   // recursive. When its owner ends it goes to the next who waits
public:
    const char* kind() const override { return "mutex"; }
    bool waitable() const override { return true; }
    bool ready(Thread& t) override { return owner == nullptr || owner == &t; }
    void take(Thread& t) override { owner = &t; ++count; }
    Thread* owner = nullptr;
    uint32_t count = 0;
};
// A block that a service or the game shares. When the block belongs to the system, `bytes` holds it until the game maps it; then `address` says where it is, and whoever
// writes it writes there (data()).
class SharedMemory : public Object {
public:
    const char* kind() const override { return "shared memory"; }
    uint32_t size = 0, address = 0;
    std::vector<uint8_t> bytes;
    uint8_t* data(Process& p) { return address ? p.pointer(address, size) : bytes.data(); }
};

class Session;
// One end of a conversation, on the side of the system. A class of the services derives from it (ipc/service.hpp).
class SessionHandler {
public:
    virtual ~SessionHandler() = default;
    virtual void request(Thread& caller, uint32_t* command_buffer) = 0;                     // 64 words at the caller's thread-local storage + 0x80; the answer goes there
};
class Session : public Object {
public:
    explicit Session(std::shared_ptr<SessionHandler> h) : handler(std::move(h)) {}
    const char* kind() const override { return "session"; }
    std::shared_ptr<SessionHandler> handler;
};

class Thread : public Object {
public:
    const char* kind() const override { return "thread"; }
    bool waitable() const override { return true; }
    bool ready(Thread&) override { return finished; }
    GuestThread* guest = nullptr;
    uint32_t id = 0, priority = 0x30;
    int32_t processor = 0;
    bool finished = false;
    arm::A32Context& context() { return guest->context(); }
    uint32_t* command_buffer(Process& p) { return p.at<uint32_t>(guest->local() + kCommandBuffer, 64); }
};

class KernelServices {                          // what the services use of the kernel
public:
    virtual ~KernelServices() = default;
    virtual Process& process() = 0;
    virtual const SystemConfig& config() const = 0;
    virtual Tick now() const = 0;

    virtual Handle open(ObjectPtr object) = 0;                                              // a new handle in the title's table; 0 when it is full
    virtual ObjectPtr find(Handle handle) = 0;                                              // the two pseudo handles too. null: invalid
    template <class T> std::shared_ptr<T> find_as(Handle handle) { return std::dynamic_pointer_cast<T>(find(handle)); }
    virtual Result close(Handle handle) = 0;

    virtual void signal(Event& event) = 0;                                                  // wakes who waits, and the scheduler looks again at the next chance
    virtual void clear(Event& event) = 0;
    virtual void release(Semaphore& semaphore, int32_t count) = 0;
    virtual void release(Mutex& mutex) = 0;                                                 // once, by its owner
    virtual Thread& current() = 0;
    // The calling thread sleeps until `done` is true or time is over: a service that has to wait for something of the host (typing, a socket).
    virtual bool wait_until(const std::function<bool()>& done, Tick timeout) = 0;

    // Something at a moment of guest time, on the host thread, outside any guest thread.
    using Alarm = uint64_t;
    virtual Alarm at(Tick when, std::function<void()> what) = 0;
    virtual void cancel(Alarm alarm) = 0;

    virtual void add_port(const std::string& name, std::function<std::shared_ptr<SessionHandler>()> make) = 0;         // svcConnectToPort: "srv:", "err:f"
    virtual void end_process(const std::string& why) = 0;
};

// kernel/create.cpp. `start` makes the main thread; the services are added before (services/all.cpp).
class KernelCore : public KernelServices, public Kernel {
public:
    static std::unique_ptr<KernelCore> create(const SystemConfig& config);
    virtual void set_process(Process& process) = 0;
    virtual void start(const Title& title) = 0;
    virtual void run(Tick until) = 0;
    virtual bool over() const = 0;                                                          // the title is
};

}  // namespace nue::legacy::n3ds::kernel
