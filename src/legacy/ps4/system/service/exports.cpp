// system/service: libSceSystemService and libSceUserService. Package ps4-system-services. What the host says (set_background, close_title) is kept from now on; no
// function for the title is here yet.
#include "module.hpp"

#include <atomic>

namespace nue::legacy::ps4 {
namespace { std::atomic<bool> g_background{false}, g_closing{false}; }
void set_background(bool background) { g_background = background; }
void close_title() { g_closing = true; }
}  // namespace nue::legacy::ps4

namespace nue::legacy::ps4::system {

void add_service(Services& s) {
    s.initial_user = [] { return system_configuration().user_id; };
    s.in_background = [] { return g_background.load(); };
}

}  // namespace nue::legacy::ps4::system
