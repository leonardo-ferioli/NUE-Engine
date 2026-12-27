// PS-X EXE, the only executable the console's kernel loads: a header of 2048 bytes and one image for a fixed address. And SYSTEM.CNF, the file that names the one to start.
#pragma once

#include "nue_legacy/mips/program.hpp"

#include <span>

namespace nue::legacy::ps1 {

struct Exe {
    uint32_t pc = 0, gp = 0;                                         // where it starts, $gp (0: leave it)
    uint32_t address = 0, size = 0;                                  // of the image, which follows the header in the file
    uint32_t zero_address = 0, zero_size = 0;                        // to fill with zeros before it starts
    uint32_t stack = 0, stack_offset = 0;                            // $sp = stack + stack_offset; 0: the caller's
    std::span<const uint8_t> image;                                  // inside the file's bytes
};
inline constexpr uint32_t kExeHeader = 0x800;

// False with a message: no "PS-X EXE", an image outside the file or outside RAM.
bool parse_exe(std::span<const uint8_t> file, Exe* out, std::string* error);
// Copies the image and clears the zero range. `ram`: the console's 2 MiB.
void place_exe(const Exe& exe, uint8_t* ram);
// For the recompiler: one section with code and data together.
mips::Program program_from_exe(const Exe& exe, const std::string& name);

struct SystemCnf {
    std::string boot = "cdrom:\\PSX.EXE;1", argument;                // BOOT = cdrom:\SLUS_123.45;1 argument
    uint32_t threads = 4, events = 16, stack = 0x801FFF00;           // TCB, EVENT, STACK: hexadecimal in the file
};
SystemCnf parse_system_cnf(const std::string& text);                 // a missing line keeps its default

}  // namespace nue::legacy::ps1
