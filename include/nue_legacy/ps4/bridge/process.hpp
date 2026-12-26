// The title in memory: its program and its modules, loaded, linked and started.
//
//   load_module(bytes, size, {"/app0/sce_module/libc.prx", &libc_module}, &error);      the title's own modules and its program, in any order
//   load_module(bytes, size, {"/app0/eboot.bin", &eboot_module}, &error);
//   link_modules(&error);                                                               imports, relocations, thread-local storage
//   start_title({});                                                                    its own thread: the host's main thread is free for the window
//   while (!wait_title(0, &code)) pump_events();
//
// The host program loads every module that has recompiled code, also those the title asks for by name while it runs: only the program can bring their C++. What start_title starts
// is the program and what it needs, directly or through others (the `needed` list of the files). The rest is linked and waits: sceKernelLoadStartModule finds it with module_named
// and runs its start with start_module. A path nobody loaded is an error of the title's own kind (ENOENT) and a line in the log that names the file to recompile.
//
// The code of an image is never run: it is there because programs keep constants and tables next to it. An import is looked for in the title's own modules first, then
// in the layer's libraries (library.hpp): the C library a game ships with is its own.
#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::ps4 {

struct ModuleOptions {
    const char* path = "";                                              // as the title knows it
    const X64Module* code = nullptr;                                    // <name>_module of the generated code. Null: data only (tests of the loader)
};
struct ModuleSegment { uint64_t address = 0, bytes = 0; uint32_t protection = 0; };
struct Module {
    int32_t handle = 0;                                                 // what sceKernelLoadStartModule returns; 0 is the program
    std::string path, name;                                             // "libc.prx"
    uint64_t base = 0, size = 0;
    std::vector<ModuleSegment> segments;
    bool program = false, started = false;
    bool needed = false;                                                // by the program, directly or not: start_title starts it. Known after link_modules
    uint64_t entry = 0, init = 0, fini = 0;                             // addresses; 0: none
    std::vector<uint64_t> init_array, fini_array;
    uint64_t process_param = 0, module_param = 0;                       // addresses
    uint64_t eh_frame_hdr = 0, eh_frame_hdr_bytes = 0, eh_frame = 0, eh_frame_bytes = 0;
    uint32_t tls_module = 0;                                            // 0: no thread-local storage
    uint32_t sdk_version = 0;
    uint8_t fingerprint[20] = {};
};

const Module* load_module(const void* file, size_t bytes, const ModuleOptions& options, std::string* error);       // null: `error` says why. The bytes are not kept
bool link_modules(std::string* error);                                  // everything loaded since the last call
int32_t start_module(X64Context& c, const Module& module, uint64_t arguments, uint64_t pointer);                   // module_start; once
bool unload_module(const Module& module);                               // its memory stays: threads may be inside

const Module* module_by_handle(int32_t handle);
const Module* module_at(uint64_t address);                              // null outside every image
const Module* module_named(std::string_view name);                      // "libc.prx", "libc" or a whole path
void for_each_module(const std::function<void(const Module&)>& visit);  // the program first
uint64_t find_symbol(const Module& module, std::string_view nid);       // an export of an image; 0: none

struct TitleOptions {
    std::vector<std::string> arguments;                                 // argv[1] and on; argv[0] is the program's path
    uint64_t stack_bytes = 2 << 20;                                     // the program's own parameters win over it
};
bool start_title(const TitleOptions& options);                          // starts the modules the program needs in the order of their dependencies, then its entry point
bool wait_title(uint32_t milliseconds, int* code);                      // true when it has ended

// How a title ends: exit, sceKernelTerminate... `handler` may stop the host its own way; without it, or if it returns, the process ends.
void set_exit_handler(std::function<void(int code)> handler);
[[noreturn]] void exit_title(int code);

}  // namespace nue::legacy::ps4
