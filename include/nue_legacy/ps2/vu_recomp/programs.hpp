// The programs that are to be translated: how a port collects them while a game runs, and how the tool finds them in files.
//
// In the port, on the developer's machine:
//   vu1.met = [&](uint32_t start, uint32_t begin, std::span<const uint8_t> code) { write_program("vu_programs", vu1.number(), start, begin, code); };
//   collect_targets("vu_programs");
// and later, in the tool or in a test:
//   std::vector<ProgramCode> programs;
//   read_programs("vu_programs", programs, error);
//
// A program is one file, vu<unit>_<start>_<begin>_<hash>.bin: the bytes of the code memory from <begin> on, as VectorUnit::met gives them. Beside it <the same name>.targets may stand: a text with one byte address in a
// line, hexadecimal, for places that a jump through a register goes to and that the code does not show.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::ps2::vu_recomp {

struct ProgramCode {
    std::string name;                                            // of the file, without its ending
    unsigned unit = 1;
    uint32_t start = 0, begin = 0;                               // byte addresses: the first instruction, and where `code` lies
    std::vector<uint8_t> code;
    std::vector<uint32_t> targets;                               // byte addresses
};

std::string program_name(unsigned unit, uint32_t start, uint32_t begin, std::span<const uint8_t> code);
// Writes one file, unless it is there. False, and a line in the log, when it cannot.
bool write_program(const std::string& folder, unsigned unit, uint32_t start, uint32_t begin, std::span<const uint8_t> code);
// From now on a jump that leaves a translation (run_on) also adds its target to the .targets of its program in this folder. An empty name ends it.
void collect_targets(const std::string& folder);

// All programs of a folder, in the order of their names, behind what is in `out`. Files with other names are not looked at.
bool read_programs(const std::string& folder, std::vector<ProgramCode>& out, std::string& error);

// Programs inside a file: an ELF, or anything that has the packets of VIF as they are sent.
struct ScanOptions {
    unsigned unit = 1;                                           // which unit's programs these are: nothing in a file says it
    std::vector<uint32_t> starts;                                // byte addresses where programs are started, besides those that are found
    bool find_starts = true;                                     // from MSCAL, MSCALF and vcallms. A start is only taken where there is code
};
struct ScanResult {
    std::vector<ProgramCode> programs;                           // one for each start of each piece of code
    unsigned packets = 0, sections = 0;                          // MPG packets; .vutext sections without any
    bool continues = false;                                      // there is an MSCNT: programs are also started where others end
};
ScanResult scan(std::span<const uint8_t> file, const ScanOptions& options);
// More of the same: for each program the places where MSCNT would go on after it, until there are no new ones
void add_continuations(std::vector<ProgramCode>& programs);

}  // namespace nue::legacy::ps2::vu_recomp
