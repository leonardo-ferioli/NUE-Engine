// Whether a module that could be read is one that a driver may be given: the rules of the SPIR-V specification (2.16) and of Vulkan's environment for it that a
// translator can break. Each throws Fault. It is not all of spirv-val; README.md has the list.
#pragma once
#include "isa/opcodes.hpp"
#include "load/program.hpp"

namespace nue::legacy::spirv::detail {

void check_interface(const Program& p);                       // interface.cpp: entry point, modes, locations, built-in variables, bindings
void check_layouts(const Program& p);                         // layout.cpp: offsets and strides of buffers
void check_capabilities(const Program& p);                    // capabilities.cpp
void check_code(const Program& p, const Routine& r);          // code.cpp and its parts: what each instruction takes and returns
void check_flow(const Program& p, const Routine& r);          // flow.cpp: merges, loops, and every id defined on the way to its use

// Calls f(id) for every id among the operands, without its result and its result's type.
template <class F>
void each_id(const Program& p, const Instruction& in, std::vector<isa::Piece>& pieces, F&& f) {
    const uint32_t* words = p.words.data() + in.at;
    isa::cut({words, size_t(words[0] >> 16)}, pieces);
    for (const isa::Piece& piece : pieces) if (piece.kind == 'i') f(Id(words[piece.at]));
}

}  // namespace nue::legacy::spirv::detail
