// Puts a program into guest memory and its functions into the table: the part of starting a guest that is the same on every console of the family.
#pragma once
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/ppc/program.hpp"

namespace nue::legacy::ppc {

// Commits and fills the sections of a program with fixed addresses. Sections share pages: a page is committed once and never cleared again.
nue_result place(GuestMemory& memory, const Program& program);

// Stops the program with a text, after writing it to NUE's log and to stderr. The handler may show it; it must not return. Tests set one that throws or jumps.
using FatalHandler = void (*)(const char* text);
void set_fatal_handler(FatalHandler handler);
[[noreturn]] void fatal(const char* format, ...);

const char* stop_name(PPCStop why);      // "no function at", ...: the default `stop` hook prints it with the address, LR and the text it was given

}  // namespace nue::legacy::ppc
