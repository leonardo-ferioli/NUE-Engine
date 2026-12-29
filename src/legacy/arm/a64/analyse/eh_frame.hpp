// The unwind tables of a module: where each function begins and how long it is, and where exceptions land in it. A module that throws has them even when it has no symbols.
#pragma once
#include "a64/analyse/graph.hpp"

namespace nue::legacy::arm::tool::a64::find {

struct Unwound { uint32_t start = 0, size = 0; std::vector<Pad> pads; };       // pads: from the table of the function's language, all offsets from the start of the image
struct UnwindTables {
    std::vector<Unwound> functions;                                             // by address, each start once
    std::vector<std::string> problems, notes;                                   // what is damaged, with its place; the rest was read
};
// Program::eh_frame_header names .eh_frame_hdr (LSB, "Exception Frames"), which names .eh_frame. Empty when the program has none.
UnwindTables read_unwind_tables(const Program& program);

}  // namespace nue::legacy::arm::tool::a64::find
