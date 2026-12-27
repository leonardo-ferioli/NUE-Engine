// A PlayStation 3 process around recompiled code: its memory, the functions it imports by the hash of their names, system calls, threads and function descriptors.
//
//   const Export kPad[] = {NUE_PS3_EXPORT(cellPadInit), NUE_PS3_EXPORT(cellPadGetData), ...};
//   runtime.add_library("sys_io", kPad);                              // module ps3/input
//   runtime.set_syscall(403, adapt_cell<&sys_tty_write>);             // module ps3/system
//   runtime.load(executable, guest_module);
//   int code = runtime.run({"/dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN"});
//
// An import that nobody provides gets an address too: the program loads, and stops with the library's and the function's name when it calls it.
#pragma once
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/ppc/abi_cell.hpp"
#include "nue_legacy/ppc/module.h"
#include "nue_legacy/ps3/bridge/errors.hpp"
#include "nue_legacy/ps3/bridge/lock_lines.hpp"
#include "nue_legacy/ps3/bridge/regions.hpp"
#include "nue_legacy/ps3/loader/executable.hpp"

#include <functional>
#include <memory>
#include <span>
#include <string>

namespace nue::legacy::ps3 {

using ppc::PPCContextCell;
class Runtime;

enum class Status : uint8_t { Done, Accepted /* answers and does nothing */, Missing /* stops when it is called */ };
struct Export { const char* name; ppc::PPCFunctionCell* function; Status status = Status::Done; const char* note = ""; uint32_t id = 0 /* 0: function_id(name) */; };
struct Variable { const char* name; uint32_t bytes; void (*fill)(Runtime& runtime, uint32_t address); };          // data the game imports
#define NUE_PS3_EXPORT(function) ::nue::legacy::ps3::Export { #function, ::nue::legacy::ppc::adapt_cell<&function> }
#define NUE_PS3_ACCEPTED(function, note) ::nue::legacy::ps3::Export { #function, ::nue::legacy::ppc::adapt_cell<&function>, ::nue::legacy::ps3::Status::Accepted, note }

// A thread of the guest is a thread of the host. What the bridge keeps for it; ctx.host points here.
struct Thread {
    PPCContextCell* context = nullptr;
    uint32_t id = 0, stack = 0, stack_size = 0, tls = 0;        // guest addresses; tls: what r13 - 0x7030 is
    void* kernel = nullptr;                                     // the system module's own
};
struct ThreadDesc { uint32_t entry = 0 /* a descriptor */; uint64_t argument = 0; uint32_t stack_size = 0x10000, tls = 0; const char* name = ""; };

class Runtime {
public:
    struct Desc { uint64_t timebase = 79800000; bool raw_spu_window = true; std::function<void(const char* text)> on_stop; };
    static std::unique_ptr<Runtime> create(const Desc& desc, std::string* error);
    virtual ~Runtime() = default;

    virtual uint8_t* base() = 0;                                // host address of guest address 0
    virtual ArenaMemory& arena() = 0;
    virtual Regions& regions() = 0;
    virtual LockLines& lock_lines() = 0;
    virtual ppc::PPCFunctionTable& functions() = 0;

    // ---- what the system gives. The tables are kept, not copied; the last one added for a library wins. From any thread, before or while the game runs
    virtual void add_library(const char* library, std::span<const Export> exports) = 0;
    virtual void add_variables(const char* library, std::span<const Variable> variables) = 0;
    virtual void set_syscall(uint32_t number, ppc::PPCFunctionCell* handler) = 0;           // arguments r3-r10, result r3; a handler that takes the context may answer in more registers
    virtual void replace(const char* library, const char* name, ppc::PPCFunctionCell* function) = 0;
    virtual uint32_t find_export(const char* library, uint32_t id) = 0;                     // the address of a descriptor: of a loaded module's, or of the layer's. 0: none
    // A function of the host as the guest sees one: the address of a descriptor. The same one for the same function.
    virtual uint32_t descriptor(ppc::PPCFunctionCell* function, const char* name) = 0;
    // Accesses to [first, first + bytes), above 0xE0000000: raw SPU registers.
    struct Window { std::function<uint64_t(uint32_t address, uint32_t bytes)> load; std::function<void(uint32_t address, uint64_t value, uint32_t bytes)> store; };
    virtual void set_window(uint32_t first, uint32_t bytes, Window window) = 0;

    // ---- the game
    virtual bool load(const Executable& executable, const ppc::PPCModule& code, std::string* error) = 0;      // the program or one of its modules: memory, functions, imports
    virtual const Executable* program() const = 0;
    virtual int run(std::span<const std::string> arguments) = 0;                           // the main thread, until the process ends. Its exit code
    [[noreturn]] virtual void exit_process(int code) = 0;                                   // from a guest thread
    virtual uint32_t layer_alloc(uint32_t bytes, uint32_t align = 16) = 0;                  // guest memory for the layer's own objects, zeroed. 0: none left

    // ---- threads
    virtual Thread* create_thread(const ThreadDesc& desc, std::function<void(uint64_t result)> ended) = 0;     // does not run yet
    virtual void start_thread(Thread& thread) = 0;
    [[noreturn]] virtual void exit_thread(uint64_t result) = 0;                             // the running one
    virtual void interrupt_waits() = 0;                                                     // the process ends: wait_* of services return
};
Runtime& runtime();                                             // the one of this process: the generated code and the exports have no other way to it
Thread& current_thread();                                       // of a guest thread; stops elsewhere
PPCContextCell& current_context();

}  // namespace nue::legacy::ps3
