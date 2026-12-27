// Puts the parts of the system layer together (module.hpp).
#include "module.hpp"

#include <mutex>

namespace nue::legacy::ps4 {
namespace { SystemConfig& config() { static auto* c = new SystemConfig; return *c; } }

const SystemConfig& system_configuration() { return config(); }

void add_system(const SystemConfig& value) {
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    config() = value;
    Services s{};                                      // what stays null keeps the bridge's default
    system::add_time(s);
    system::add_memory(s);
    system::add_threads(s);
    system::add_sync(s);
    system::add_files(s);
    system::add_process(s);
    system::add_exceptions(s);
    system::add_fiber(s);
    system::add_libc(s);
    system::add_service(s);
    system::add_save_data(s);
    system::add_app(s);
    system::add_dialogs(s);
    system::add_media(s);
    system::add_font(s);
    set_services(s);
}

}  // namespace nue::legacy::ps4
