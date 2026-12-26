// The PlayStation 4 system for a recompiled title: libkernel and the other system libraries over NUE. The host program calls add_system() before it loads the title's
// images; src/legacy/ps4/README.md has a complete host program.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::ps4 {

struct GuestRoot { std::string guest, host; bool writable = false; };       // "/app0" -> a path of NUE's virtual file system ("data:") or a native folder, ending in ':' or '/'

struct SystemConfig {
    std::vector<GuestRoot> roots = {{"/app0", "data:", false}, {"/download0", "user:download0/", true}, {"/temp0", "temp:", true}, {"/data", "user:data/", true}};
    std::string save_root = "user:saves/";              // one folder per user and save data directory; mounted at /savedataN
    std::string user_name = "Player";                   // the local user; never an account of the network
    int32_t user_id = 1;
    std::string locale = "en-US";                       // language, the enter button and the date format follow it, as the console's settings would
    std::string title_id = "CUSA00000", version = "01.00";       // what param.sfo says wins over these
    bool neo = false;                                   // the faster model of the console: more memory, a faster clock, sceKernelIsNeoMode
    uint32_t processors = 8;                            // cores a title sees; it starts with seven for itself
    bool forward_affinity = false;                      // apply the title's thread affinity to this machine's cores
    uint32_t io_threads = 2;                            // of asynchronous file operations
};

void add_system(const SystemConfig& config = {});       // the libraries, and services() of the bridge. Once, before load_module
const SystemConfig& system_configuration();

// What the host tells the title: it asks for these with sceSystemServiceReceiveEvent and sceSystemServiceGetStatus.
void set_background(bool background);
void close_title();                                     // asks the title to end (it may take its time: wait_title)

}  // namespace nue::legacy::ps4
