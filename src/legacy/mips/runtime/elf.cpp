#include "nue_legacy/mips/elf.hpp"

namespace nue::legacy::mips {

// Not written yet.
bool ElfFile::parse(const uint8_t*, size_t, ElfFile*, std::string* error) { if (error) *error = "the ELF reader is not written yet"; return false; }
bool program_from_elf(const ElfFile&, Profile, Program*, std::string* error) { if (error) *error = "the ELF reader is not written yet"; return false; }

}  // namespace nue::legacy::mips
