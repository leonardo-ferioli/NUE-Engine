// The parts of the output that are not functions, each a text (tables.cpp, output_report.cpp); output.cpp puts them into files.
#pragma once

#include "emit/function.hpp"

namespace nue::legacy::sm83::recomp {

// Everything that is written about one program.
struct Output {
    const Config& config;
    const Analysis& analysis;
    std::set<Location> hooked;                     // where a function of the port runs instead
    std::vector<Run> runs;                         // in the order of the numbers that the tables give them: the first is 1
};

// Code in memory (ram.cpp): the whole text of `<name>.ram.cpp`, with kWritten first. If there are blocks it defines `extern const RamBlock <prefix>ram_blocks[]`, in the order that program.hpp asks for. `report`: its
// part of <name>.report.txt.
struct RamFile { std::string text; unsigned blocks = 0; std::string report = {}; };

std::string header_text(const Output& o);                       // <name>.h
std::string program_text(const Output& o, const RamFile& ram);  // <name>.program.cpp
std::string report_text(const Output& o, const RamFile& ram);   // <name>.report.txt

// What a name of the configuration or of a symbol file is called in C++.
std::string cpp_name(const std::string& text);

}  // namespace nue::legacy::sm83::recomp
