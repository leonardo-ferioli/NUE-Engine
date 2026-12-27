// Nothing yet: the package gba-bios-saves puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "bios.hpp"

namespace nue::legacy::gba {
std::unique_ptr<Bios> Bios::create() { return nullptr; }
}  // namespace nue::legacy::gba
