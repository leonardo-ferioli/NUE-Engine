// Nothing yet: the package gba-bios-saves puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "saves.hpp"

namespace nue::legacy::gba {
std::unique_ptr<SaveMemory> SaveMemory::create(SaveKind, std::vector<uint8_t>) { return nullptr; }
}  // namespace nue::legacy::gba
