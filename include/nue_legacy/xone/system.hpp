// The Xbox One system for a recompiled title: configuration, start and end. The host program is described in docs/LEGACY_XONE.md.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

#include <functional>
#include <string>
#include <vector>

namespace nue::legacy::xone {

struct Drive { char letter; std::string root; bool writable; };        // `root`: a path of NUE's virtual file system, or a native one, ending in ':' or '/'

struct SystemConfig {
    size_t context_size = sizeof(X64Context);       // the host's own X64Context may have more fields than the layer knows
    std::vector<Drive> drives = {{'G', "data:", false}, {'T', "temp:", true}, {'D', "user:", true}};       // package, temporary, scratch
    char current_drive = 'G';                       // where a relative path starts
    std::string save_root = "user:saves/";          // connected storage: one folder per user and container
    uint64_t default_stack = 1 << 20;               // guest stack of a thread that asks for less; the loader raises it to what the program's header says
    uint32_t processors = 6;                        // cores a title sees
    bool forward_affinity = false;                  // apply the title's thread affinity to this machine's cores
    uint64_t title_memory = 5ull << 30;             // what TitleMemoryStatus reports as the title's
    uint32_t io_threads = 2;
    std::string locale = "en-US";
    std::string package_name = "Title", package_family = "Title_0000000000000", package_publisher = "CN=Unknown", title_id = "00000000", service_config_id;
    uint16_t package_version[4] = {1, 0, 0, 0};
    std::vector<uint32_t> installed_chunks;         // the numbers of the package's pieces, for titles that wait to be told of each. Empty: not known, and none is told
    std::string command_line;                       // what the program finds in argv; empty: the package's name and ".exe"
    std::string user_name = "Player";               // the local profile; never a Microsoft account
    std::string launch_arguments;                   // how it was launched: what a title finds in the arguments of its Activated event
    float window_width = 1920, window_height = 1080;                    // CoreWindow.Bounds
    std::function<void(const std::string& arguments)> on_restart;       // the title wants to be started again with other arguments; on_exit comes after it
    std::function<void(int code)> on_exit;          // the title ended itself (exit, ExitProcess). Without it, or if it returns, the process ends
};

void configure(const SystemConfig& config);         // before any guest code
const SystemConfig& configuration();

// For the generated code: `void x64_cpuid(X64Context& c) { xone::cpuid(c); }` and so on.
void cpuid(X64Context& c);                          // the console's processor: SSE4.2, AVX, F16C, BMI1; no AVX2, no FMA
uint64_t rdtsc();                                   // 1.75 GHz
[[noreturn]] void trap(X64Context& c, uint64_t address, const char* why);

[[noreturn]] void exit_title(int code);

// For whoever reads the title's memory from outside its code, such as a renderer. Calls `use` and returns true; until `use` ends, a VirtualFree or VirtualProtect that
// would make these bytes unreadable waits, and nothing else does. False, without a call, when some of the bytes are not committed, not readable or were given back.
// Memory that never came from VirtualAlloc counts as there: only the title knows when it frees a block of the heap. `use` can hold more memory, and must not wait for a
// thread that may be giving back what is held, nor run the title's code.
bool hold_memory(const void* memory, uint64_t bytes, const std::function<void()>& use);

// RaiseException of the title (its own exceptions and, in some programs, C++ ones): the program that has the recompiled functions looks for the handler.
using RaiseHook = void (*)(X64Context& c, uint32_t code, uint32_t flags, uint32_t count, const uint64_t* arguments);
void set_raise_hook(RaiseHook hook);

}  // namespace nue::legacy::xone
