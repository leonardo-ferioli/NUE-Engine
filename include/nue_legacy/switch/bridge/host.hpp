// Between recompiled code of a Switch title and the host: host functions at addresses that the guest can keep, imports by symbol name, system calls, and what every part of
// the console needs of the kernel. One Host per title. The modules of the console add themselves to it; nothing here knows them.
//
//   static const HostSymbol kSymbols[] = {NUE_NX_SYMBOL("_ZN2nn2oe16GetOperationModeEv", &GetOperationMode)};
//   host.add_symbols(kSymbols);                                            // from then on imports of that name go to the host function
#pragma once
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_legacy/switch/loader/module.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::nx {

using Handle = uint32_t;
using Result = uint32_t;                        // module | description << 9; 0 is success
constexpr Result result(uint32_t module, uint32_t description) { return module | description << 9; }
inline constexpr Handle kCurrentThread = 0xFFFF8000, kCurrentProcess = 0xFFFF8001;

enum class State : uint8_t { Done, Accepted };  // Accepted: answers what a title expects and does nothing; said in the log the first time
struct HostSymbol { const char* name; arm::A64Function function; State state = State::Done; const char* note = ""; };
#define NUE_NX_SYMBOL(name, ...) ::nue::legacy::nx::HostSymbol { name, &::nue::legacy::arm::a64_host<__VA_ARGS__> }

class Service;                                  // service.hpp

// What the parts of the console use of the kernel (switch/system). The tests of a part have a small one of their own (tests/legacy/switch/bridge/test_kernel.hpp).
class Kernel {
public:
    virtual ~Kernel() = default;
    virtual void svc(arm::A64Context& c, uint32_t number) = 0;
    // An event with two ends, as svcCreateEvent makes them: handles in the title's table.
    struct Event { Handle writable = 0, readable = 0; };
    virtual Event create_event(bool clear_by_itself = false) = 0;
    virtual void signal(Handle writable) = 0;
    virtual void clear(Handle either) = 0;
    virtual Handle copy_handle(Handle handle) = 0;                                          // another handle of the same object, for a message
    virtual void close(Handle handle) = 0;
    // Memory of the system that the title maps where it wants. data(): where it is now, always readable and writable for the host.
    struct SharedMemory { virtual ~SharedMemory() = default; virtual uint8_t* data() = 0; uint64_t bytes = 0; };
    virtual Handle create_shared_memory(uint64_t bytes, bool title_writes, std::shared_ptr<SharedMemory>& memory) = 0;
    virtual bool transfer_memory(Handle handle, uint64_t& address, uint64_t& bytes) = 0;    // what a title gave with svcCreateTransferMemory
    virtual uint64_t ticks() = 0;               // 19,200,000 a second
    // The core goes to another thread of the title while the host does something slow, and comes back before the function returns.
    virtual void blocking(const std::function<void()>& work) = 0;
};
inline constexpr uint64_t kTicksPerSecond = 19200000;

class Host {
public:
    static std::unique_ptr<Host> create();
    virtual ~Host() = default;

    virtual arm::A64Code& code() = 0;
    virtual const arm::A64Host& processor() const = 0;                                      // the hooks for a64_clear(): system calls go to the kernel, stops say where
    virtual void set_kernel(Kernel* kernel) = 0;
    virtual Kernel& kernel() = 0;

    // The same address for the same function, for good: titles store and compare them.
    virtual uint64_t address_of(arm::A64Function function, const char* name) = 0;
    virtual void add_symbols(std::span<const HostSymbol> symbols) = 0;                      // a later one of the same name wins: that is how a port replaces one
    virtual const HostSymbol* find_symbol(std::string_view name) const = 0;
    // What an import gets that nobody has: an address that stops with "main: <name> is not implemented (called from main+0x1234)" when it is called.
    virtual uint64_t missing(const std::string& name, const std::string& importer) = 0;

    // Modules that are in memory, in the order in which names are looked up in them. link(): host symbol, the module's own, another module's, 0 for a weak one, missing().
    virtual void add_module(const Module& module, uint64_t address) = 0;
    virtual void remove_module(uint64_t address) = 0;
    virtual uint64_t link(const Module& importer, const Symbol& symbol) = 0;
    virtual uint64_t find_export(std::string_view name) const = 0;                          // the address of a defined symbol of any module; 0: none

    // Services by name, for "sm:". `make` is called for each session.
    virtual void add_service(const char* name, std::function<std::shared_ptr<Service>()> make) = 0;
    virtual std::shared_ptr<Service> connect(std::string_view name) = 0;                    // null: nobody has it

    // Frame pointers of the guest, innermost first: "sdk+0x1234 (nn::os::...)".
    virtual std::string backtrace(const arm::A64Context& c, uint32_t frames = 24) const = 0;
};

// The thread that is running guest code, or null. Set by whoever starts guest threads.
arm::A64Context* current();
void set_current(arm::A64Context* c);

}  // namespace nue::legacy::nx
