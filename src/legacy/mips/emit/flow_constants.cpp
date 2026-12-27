#include "emit/flow_constants.hpp"

namespace nue::legacy::mips::recomp {

void Constants::forget() {
    known_.fill({});
    known_[0] = {Kind::number, 0};
}

void Constants::after(const Instruction& i, bool moved) {
    // What goes to the host may change any register.
    if (!i.valid || i.descriptor->isTrap || i.id == RABBITIZER_INSTR_ID_cpu_syscall || i.id == RABBITIZER_INSTR_ID_cpu_break || (i.op() == 0x10 && i.rs() >= 16)) return forget();

    const Known rs = known_[i.rs()], rt = known_[i.rt()];
    const uint32_t low = uint32_t(i.simm());
    unsigned to = i.rt();
    Known result;
    bool followed = true;
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_lui: result = moved ? Known{Kind::section, 0} : Known{Kind::number, i.imm() << 16}; break;
    case RABBITIZER_INSTR_ID_cpu_addiu: case RABBITIZER_INSTR_ID_cpu_daddiu: case RABBITIZER_INSTR_ID_cpu_addi: case RABBITIZER_INSTR_ID_cpu_daddi:
        if (moved || rs.kind == Kind::section) result = {Kind::section, 0};
        else if (rs.kind == Kind::number) result = {Kind::number, rs.value + low};
        break;
    case RABBITIZER_INSTR_ID_cpu_ori:
        if (moved || rs.kind == Kind::section) result = {Kind::section, 0};
        else if (rs.kind == Kind::number) result = {Kind::number, rs.value | i.imm()};
        break;
    case RABBITIZER_INSTR_ID_cpu_addu: case RABBITIZER_INSTR_ID_cpu_daddu: case RABBITIZER_INSTR_ID_cpu_or:
        to = i.rd();
        if (i.rt() == 0) result = rs;
        else if (i.rs() == 0) result = rt;
        else if (rs.kind == Kind::number && rt.kind == Kind::number) result = {Kind::number, i.id == RABBITIZER_INSTR_ID_cpu_or ? rs.value | rt.value : rs.value + rt.value};
        break;
    default: followed = false; break;
    }
    uint32_t lost = i.writes();
    if (i.op() == 0x38 || i.op() == 0x3C) lost |= 1u << i.rt();                                       // sc, scd: the decoder's table does not say that they write rt
    if (i.id >= RABBITIZER_INSTR_ID_cpu_MAX) lost |= 1u << i.rs() | 1u << i.rt() | 1u << i.rd();      // the instructions of one processor: whatever they name
    for (unsigned n = 1; n < 32; ++n) if (lost >> n & 1) known_[n] = {};
    if (followed && to) known_[to] = result;
}

}  // namespace nue::legacy::mips::recomp
