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
//
// Any thread may call any of this, also while the title runs. A Module stays where it is, whatever happens to it, until the process ends. Its fields do not change once it is
// linked, except `started`, which changes under start_module, stop_module and unload_module, and `needed`, when a later link_modules brings somebody who needs it.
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
    int32_t handle = 0;                                                 // what sceKernelLoadStartModule returns; 0 is the program, the others count from 1 as they are loaded
    std::string path, name;                                             // "libc.prx"
    uint64_t base = 0, size = 0;
    std::vector<ModuleSegment> segments;
    bool program = false, started = false;
    bool needed = false;                                                // by the program, directly or not: start_title starts it. Known after link_modules
    uint64_t entry = 0, init = 0, fini = 0;                             // addresses; 0: none
    std::vector<uint64_t> init_array, fini_array;                       // the start code of the module goes through them itself. Known after link_modules
    uint64_t process_param = 0, module_param = 0;                       // addresses
    uint64_t eh_frame_hdr = 0, eh_frame_hdr_bytes = 0, eh_frame = 0, eh_frame_bytes = 0;
    uint32_t tls_module = 0;                                            // 0: no thread-local storage. Known after link_modules, like tls_offset
    uint32_t sdk_version = 0;
    uint8_t fingerprint[20] = {};
    uint64_t tls = 0, tls_file_bytes = 0, tls_bytes = 0, tls_alignment = 0, tls_offset = 0;     // address of what a thread's copy starts as; its distance below the thread pointer
};
inline constexpr int32_t kFirstSystemModule = 0x2000;                   // no image has this handle or a higher one: they are for what the layer stands for (libkernel...)

const Module* load_module(const void* file, size_t bytes, const ModuleOptions& options, std::string* error);       // null: `error` says why. The bytes are not kept
bool link_modules(std::string* error);                                  // everything loaded since the last call. False: the module that `error` names stays unusable

// Runs the module's start (DT_INIT, which runs module_start) with these arguments, after that of the modules it needs, and returns its answer. Once: while it is started this
// returns the same answer again, and a thread that comes while another starts it waits. A module that answers with a negative number is not started. -1: it is not linked.
int32_t start_module(X64Context& c, const Module& module, uint64_t arguments, uint64_t pointer);
// Its end (DT_FINI, which runs module_stop). 0 when it was not started.
int32_t stop_module(X64Context& c, const Module& module, uint64_t arguments, uint64_t pointer);
// The title does not want it any more; stops it if nobody has. Its memory stays: threads may be inside. It waits again as before its start, and starts with fresh data if the
// title loads it again. False: nobody can unload it (the program, or what the program needs), or it was not started.
bool unload_module(const Module& module);

const Module* module_by_handle(int32_t handle);
const Module* module_at(uint64_t address);                              // null outside every image
const Module* module_named(std::string_view name);                      // "libc.prx", "libc" or a whole path
void for_each_module(const std::function<void(const Module&)>& visit);  // the program first
uint64_t find_symbol(const Module& module, std::string_view nid);       // an export of an image, of a thread-local variable this thread's; 0: none

struct ProgramParameters {                                              // what the program says about itself, or what the console takes when it says nothing
    std::string process_name, main_thread_name;
    int32_t main_thread_priority = 700;
    uint64_t main_thread_stack = 0;                                     // bytes; 0: it does not say
    uint64_t flexible_memory = 0;                                       // the same
};
ProgramParameters program_parameters();                                 // after link_modules

struct TitleOptions {
    std::vector<std::string> arguments;                                 // argv[1] and on; argv[0] is the program's path
    uint64_t stack_bytes = 2 << 20;                                     // the program's own parameters win over it
};
bool start_title(const TitleOptions& options);                          // starts the modules the program needs in the order of their dependencies, then its entry point
bool wait_title(uint32_t milliseconds, int* code);                      // true when it has ended; ~0u waits as long as it takes

// How a title ends.
//   exit_title        what _exit and sceKernelTerminate... do, from any thread: nothing more of the title runs on this one. `handler` is told and may stop the host its own way:
//                     it ends the process, or leaves with exit_thread, and then wait_title answers. Without a handler, or if it returns, the process ends here. Of several calls the
//                     first counts.
//   by itself         the program's entry returns (its code), or its last thread has ended (0). The exit handlers run, `handler` is told, and wait_title answers: the process
//                     goes on.
void set_exit_handler(std::function<void(int code)> handler);
[[noreturn]] void exit_title(int code);

// What runs before a title ends by itself, and what `exit` of a C library has to run before exit_title: the functions added here, last first, then the end of every module that
// is started, last first. The program gets the address of a function that does the same (rsi at its entry), as on the console, for its own C library's list. Each runs once.
void add_exit_handler(uint64_t function, uint64_t argument);            // void function(argument), the guest's
void run_exit_handlers(X64Context& c);

}  // namespace nue::legacy::ps4
