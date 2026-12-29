// Code that arrives later. The console has no format for it: a game reads a piece of a file to an address of its own choice and calls it, and the next piece goes to the same place. So the project says where
// each piece is, and each becomes a program of its own for the recompiler. The bridge finds out by the bytes in memory which one is there (Machine::add_overlays).
#pragma once

#include "nue_legacy/mips/program.hpp"

#include <cstdint>
#include <span>
#include <string>

namespace nue::legacy::ps1 {

struct Overlay {
    std::string name;                                                // of the program and its section, and of the file that nue_ps1_program writes
    std::string file;                                                // where its bytes are: a path on the disc or on this machine
    uint32_t offset = 0, size = 0;                                   // the piece of the file. size 0: to its end
    uint32_t address = 0;                                            // where the game puts it
    uint64_t key = 0;                                                // CodeSection::key: a number that the project gives it
};

// "name=FILE,offset,size,address,key". Numbers are decimal or 0x...; FILE may have commas. False with a message.
bool parse_overlay(const std::string& text, Overlay* out, std::string* error);
// `file`: all bytes of overlay.file. False with a message when the piece is not in it, or does not fit in the console's memory.
bool program_from_overlay(const Overlay& overlay, std::span<const uint8_t> file, mips::Program* out, std::string* error);

}  // namespace nue::legacy::ps1
