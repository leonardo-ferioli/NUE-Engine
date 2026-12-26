// Nothing yet: package ps3-sysutil puts its own code in this file's place (../parts.hpp).
#include "parts.hpp"
#include "nue_legacy/ps3/system/dialogs.hpp"

namespace nue::legacy::ps3 {
void add_sysutil(Runtime&, const SystemDesc&) {}
void sysutil_event(uint64_t, uint64_t) {}
void set_dialog_host(DialogHost*) {}
}  // namespace nue::legacy::ps3
