// The title in memory (process.hpp). Package ps4-bridge-process connects the loader (nue_legacy/ps4/loader) to the window, the threads and the libraries; until then
// nothing loads, and what works is the end of a title.
#include "nue_legacy/ps4/bridge/process.hpp"

#include "nue/core.h"

#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace nue::legacy::ps4 {
namespace {
std::mutex g_mutex;
std::function<void(int)>& handler() { static auto* h = new std::function<void(int)>; return *h; }
}  // namespace

const Module* load_module(const void*, size_t, const ModuleOptions& options, std::string* error) {
    if (error) *error = std::string(options.path) + ": images are not loaded yet";
    return nullptr;
}
bool link_modules(std::string* error) { if (error) *error = "nothing is loaded"; return false; }
int32_t start_module(X64Context&, const Module&, uint64_t, uint64_t) { return -1; }
bool unload_module(const Module&) { return false; }
const Module* module_by_handle(int32_t) { return nullptr; }
const Module* module_at(uint64_t) { return nullptr; }
const Module* module_named(std::string_view) { return nullptr; }
void for_each_module(const std::function<void(const Module&)>&) {}
uint64_t find_symbol(const Module&, std::string_view) { return 0; }
bool start_title(const TitleOptions&) { return false; }
bool wait_title(uint32_t, int*) { return false; }

void set_exit_handler(std::function<void(int)> h) { std::lock_guard lock(g_mutex); handler() = std::move(h); }
void exit_title(int code) {
    std::function<void(int)> h;
    { std::lock_guard lock(g_mutex); h = handler(); }
    if (h) h(code);
    nue_log_flush();
    std::fflush(nullptr);
    std::_Exit(code);                                  // other threads of the title are still running: no destructors
}

}  // namespace nue::legacy::ps4
