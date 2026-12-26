#include "module.hpp"

namespace nue::legacy::xone::xbox {
XboxConfig g_config;

void add_xbox(const XboxConfig& config) {
    g_config = config;
    system::add_user();
    input::add_controller();
    storage::add_connected_storage();
    store::add_product();
    deployment::add_downloadable_content();
    achievements::add_notifier();
    media::add_transport_controls();
    networking::add_association_template();
    multiplayer::add_party();
    speech::add_recognizer();
    services::add_configuration();
}
void set_user_present(bool present) { system::set_present(present); }
}  // namespace nue::legacy::xone::xbox
