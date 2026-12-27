// Whether the recompiler has a translation for an instruction: the guests of these tests are made of what there is, and grow when another group of instructions comes.
#pragma once
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::test {

inline bool translated(Cpu cpu, uint32_t word, std::string* text = nullptr) {
    using namespace tool;
    Unit unit;
    unit.cpu = &profile(cpu);
    Function f;
    f.address = 0x1000;
    f.size = 8;
    f.name = "guest_00001000";
    Emitter e(unit, f);
    e.i = decode(word, 0x1000, *unit.cpu);
    if (e.i.op == Op::invalid) return false;
    const bool known = emit_integer(e) || emit_compare(e) || emit_rotate(e) || emit_load_store(e) || emit_system(e) || emit_float(e) || emit_paired(e) || emit_quantized(e) ||
        emit_vector_integer(e) || emit_vector_float(e) || emit_vector_permute(e) || emit_vector_memory(e);
    if (text) *text = e.text;
    return known && unit.problems.empty() && e.text.find("PPC_STOP") == std::string::npos;
}

}  // namespace nue::legacy::ppc::test
