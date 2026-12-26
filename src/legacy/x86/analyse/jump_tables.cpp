#include "analyse/passes.hpp"

namespace nue::legacy::x86::tool {

std::optional<JumpTable> find_jump_table(Unit&, const Insn&, const std::vector<Insn>&) { return std::nullopt; }     // package x86-analysis

}  // namespace nue::legacy::x86::tool
