// Nothing yet: package wiiu-apps puts its own code in this file's place (../parts.hpp).
#include "nue_legacy/wiiu/system/dialogs.hpp"
#include "parts.hpp"

namespace nue::legacy::wiiu {
void add_apps(Runtime&, const SystemDesc&) {}
void procui_request_exit() {}
void procui_background(bool) {}
void set_dialog_host(DialogHost*) {}
}  // namespace nue::legacy::wiiu
