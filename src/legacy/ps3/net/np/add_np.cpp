// Nothing yet: package ps3-np puts its own code in this file's place (../parts.hpp).
#include "nue_legacy/ps3/net/trophies.hpp"
#include "parts.hpp"

namespace nue::legacy::ps3 {
void add_np(Runtime&, const NetDesc&) {}
void set_trophy_listener(std::function<void(const Trophy&)>) {}
}  // namespace nue::legacy::ps3
