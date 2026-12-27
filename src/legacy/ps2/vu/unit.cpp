// VectorUnit: what the rest of the console calls.
#include "nue_legacy/ps2/vu/vu.hpp"

#include "program/interpreter.hpp"

#include <cstring>

namespace nue::legacy::ps2 {

VectorUnit::VectorUnit(unsigned number, std::span<uint8_t> code, std::span<uint8_t> data) : number_(number), code_(code), data_(data), interpreter_(std::make_unique<vu::Interpreter>(*this)) {
    registers.vf[0].f32[3] = 1.0f;
}
VectorUnit::~VectorUnit() = default;

uint32_t VectorUnit::run(uint32_t start, uint32_t limit) {
    start_ = start & uint32_t(code_.size() - 1) & ~7u;
    limit_ = limit;
    stopped = 0;
    const vu::NativeFunction function = stops == 0 ? interpreter_->native(natives_, start_) : nullptr;
    return function ? function(*this) : interpreter_->run(start_, limit);
}

void VectorUnit::code_changed(uint32_t address, uint32_t bytes) { interpreter_->changed(address & uint32_t(code_.size() - 1), bytes); }

void VectorUnit::never_ends(uint32_t at) const {
    vu::Instruction there = {};
    if (at + 8 <= code_.size()) there = vu::decode(code_.data() + at);
    mips::fatal("ps2.vu: unit %u: the program at %04X did not end within %u cycles; it is at %04X: %s", number_, start_, limit_, at, vu::text(there, at).c_str());
}

void VectorUnit::take(const EeContext& ctx) {
    std::memcpy(registers.vf, ctx.vf, sizeof registers.vf);
    std::memcpy(registers.vi, ctx.vi, sizeof registers.vi);
    registers.acc = ctx.vacc;
    registers.acc_over = ctx.vacc_over;
    registers.q = ctx.vu_q;
    registers.p = ctx.vu_p;
    registers.i = ctx.vu_i;
    registers.r = ctx.vu_r;
    registers.status = ctx.vu_status;
    registers.mac = ctx.vu_mac;
    registers.clip = ctx.vu_clip;
}

void VectorUnit::give(EeContext& ctx) const {
    std::memcpy(ctx.vf, registers.vf, sizeof registers.vf);
    std::memcpy(ctx.vi, registers.vi, sizeof registers.vi);
    ctx.vacc = registers.acc;
    ctx.vacc_over = registers.acc_over;
    ctx.vu_q = registers.q;
    ctx.vu_p = registers.p;
    ctx.vu_i = registers.i;
    ctx.vu_r = registers.r;
    ctx.vu_status = registers.status;
    ctx.vu_mac = registers.mac;
    ctx.vu_clip = registers.clip;
    ctx.vu_tpc = next_ >> 3;                                     // cfc2 reads it in instructions
}

}  // namespace nue::legacy::ps2
