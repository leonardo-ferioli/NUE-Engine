// A Wii U process around recompiled code: its memory, imports by name, host functions with addresses, threads on three emulated cores.
//
//   const Export kVpad[] = {NUE_WIIU_EXPORT(VPADInit), NUE_WIIU_EXPORT(VPADRead), ...};
//   runtime.add_library("vpad", kVpad);                               // module wiiu/input
//   runtime.load(module, guest_module);
//   int code = runtime.run(...);                                      // the start-up of wiiu/system calls the program's entry
//
// An import that nobody provides gets an address too: the program loads, and stops with the library's and the function's name when it calls it.
#pragma once
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/ppc/abi_750.hpp"
#include "nue_legacy/ppc/module.h"
#include "nue_legacy/wiiu/bridge/cores.hpp"
#include "nue_legacy/wiiu/loader/rpx.hpp"

#include <functional>
#include <memory>
#include <span>
#include <string>

namespace nue::legacy::wiiu {

using ppc::PPCContext750;
class Runtime;

enum : uint32_t { kForeground = 0xE0000000, kForegroundBytes = 64u << 20, kMem1 = 0xF4000000, kMem1Bytes = 32u << 20, kLayer = 0x01000000, kLayerBytes = 8u << 20 };

enum class Status : uint8_t { Done, Accepted /* answers and does nothing */, Missing /* stops when it is called */ };
struct Export { const char* name; ppc::PPCFunction750* function; Status status = Status::Done; const char* note = ""; };
struct Variable { const char* name; uint32_t bytes; void (*fill)(Runtime& runtime, uint32_t address); };          // an object the game imports: MEMAllocFromDefaultHeapEx, _iob ...
#define NUE_WIIU_EXPORT(function) ::nue::legacy::wiiu::Export { #function, ::nue::legacy::ppc::adapt750<&function> }
#define NUE_WIIU_EXPORT_AS(exported, function) ::nue::legacy::wiiu::Export { exported, ::nue::legacy::ppc::adapt750<&function> }
#define NUE_WIIU_ACCEPTED(function, note) ::nue::legacy::wiiu::Export { #function, ::nue::legacy::ppc::adapt750<&function>, ::nue::legacy::wiiu::Status::Accepted, note }

class Runtime {
public:
    struct Desc { uint32_t memory2 = 0x40000000 /* cos.xml max_size */; bool cores = true; std::function<void(const char* text)> on_stop; };
    static std::unique_ptr<Runtime> create(const Desc& desc, std::string* error);
    virtual ~Runtime() = default;

    virtual uint8_t* base() = 0;                                 // host address of guest address 0. Physical addresses are the same as virtual ones here
    virtual ArenaMemory& arena() = 0;                            // its allocator hands out kLayer: guest memory for the layer's own objects
    virtual ppc::PPCFunctionTable& functions() = 0;
    virtual Cores& cores() = 0;
    virtual uint64_t timebase() = 0;                             // 62,156,250 a second

    // ---- what the system gives. The tables are kept, not copied; the last one added for a library wins. Names without ".rpl"
    virtual void add_library(const char* library, std::span<const Export> exports) = 0;
    virtual void add_variables(const char* library, std::span<const Variable> variables) = 0;
    virtual void replace(const char* library, const char* name, ppc::PPCFunction750* function) = 0;
    virtual bool has_library(const char* library) = 0;
    virtual uint32_t find_export(const char* library, const char* name, bool data) = 0;     // an address the guest can call or read. 0: none
    virtual uint32_t address_of(ppc::PPCFunction750* function, const char* name) = 0;       // of a host function, the same one each time (kHostFunctions and up)

    // ---- the game
    virtual bool load(const Module& module, const ppc::PPCModule& code, std::string* error) = 0;       // libraries first, then the program
    virtual std::span<const Module* const> modules() const = 0;                              // the program last
};
Runtime& runtime();                                              // the one of this process: the exports have no other way to it
PPCContext750& current_context();                                // of the running guest thread; stops elsewhere

}  // namespace nue::legacy::wiiu
