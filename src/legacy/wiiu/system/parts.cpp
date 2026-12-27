#include "parts.hpp"

#include "nue_legacy/ppc/guest.hpp"

#include <atomic>

namespace nue::legacy::wiiu {
namespace {
std::atomic<AppIo*> g_app_io{nullptr};
}  // namespace

void set_app_io(AppIo* io) { g_app_io.store(io); }
AppIo& app_io() {
    AppIo* io = g_app_io.load();
    if (!io) ppc::fatal("wiiu: a call needs the program's I/O thread, and the threads of this system were not created");
    return *io;
}

}  // namespace nue::legacy::wiiu
