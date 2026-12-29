// Instructions that compute: each is a call of ops.h, and the table says which one and what its arguments are.
#include "recomp/emitter.hpp"

#include <array>

namespace nue::legacy::cell_spu::tool {
using isa::Insn;
using isa::Op;
using isa::Shape;

namespace {
constexpr std::array<const char*, isa::kOps> kFunctions = {
    "",
#define SPU_OP(op, function, name, format, opcode, shape) #function,
#include "decode/ops.inc"
};

std::string arguments(const Insn& n) {
    switch (isa::info(n.op).shape) {
        case Shape::TAB: case Shape::HAB: return fmt::format("r{}, r{}", n.ra, n.rb);
        case Shape::TABT: return fmt::format("r{}, r{}, r{}", n.ra, n.rb, n.rt);
        case Shape::TABC: return fmt::format("r{}, r{}, r{}", n.ra, n.rb, n.rc);
        case Shape::TA: return fmt::format("r{}", n.ra);
        case Shape::TAI: case Shape::TAO: case Shape::TAN: case Shape::TAM: case Shape::TAF: case Shape::TAS: case Shape::HAI: return fmt::format("r{}, {}", n.ra, n.imm);
        case Shape::TI: return fmt::format("{}", n.imm);
        case Shape::TU: return fmt::format("0x{:X}u", uint32_t(n.imm));
        case Shape::TTU: return fmt::format("r{}, 0x{:X}u", n.rt, uint32_t(n.imm));
        case Shape::TABX: return fmt::format("r{}, r{}, ctx.fpscr", n.ra, n.rb);
        case Shape::TABTX: return fmt::format("r{}, r{}, r{}, ctx.fpscr", n.ra, n.rb, n.rt);
        case Shape::TAX: return fmt::format("r{}, ctx.fpscr", n.ra);
        case Shape::FR: return "ctx.fpscr";
        default: return {};
    }
}
}  // namespace

std::string condition(const Insn& n) {
    const Shape s = isa::info(n.op).shape;
    return fmt::format("{}({})", kFunctions[size_t(n.op)], s == Shape::HAB || s == Shape::HAI ? arguments(n) : fmt::format("r{}", n.rt));
}

bool Emitter::compute(const Insn& n) {
    const Shape shape = isa::info(n.op).shape;
    if (shape == Shape::FW) {
        line("{}(ctx.fpscr, r{});", kFunctions[size_t(n.op)], n.ra);
        return true;
    }
    const std::string all = arguments(n);
    if (all.empty() || shape == Shape::HAB || shape == Shape::HAI) return false;
    line("r{} = {}({}{});", n.rt, kFunctions[size_t(n.op)], all, u_.float_flags && isa::notes(n.op) ? ", ctx.fpscr" : "");
    return true;
}

bool Emitter::memory(const Insn& n, uint32_t at) {
    std::string address;
    switch (isa::info(n.op).shape) {
        case Shape::LD: case Shape::SD: address = n.imm ? fmt::format("r{}.u32[3] + 0x{:X}u", n.ra, uint32_t(n.imm)) : fmt::format("r{}.u32[3]", n.ra); break;
        case Shape::LX: case Shape::SX: address = fmt::format("r{}.u32[3] + r{}.u32[3]", n.ra, n.rb); break;
        case Shape::LA: case Shape::SA: address = fmt::format("0x{:X}", uint32_t(n.imm) & kQuadMask); break;
        case Shape::LR: case Shape::SR: address = place(isa::target(n, at)); break;
        default: return false;
    }
    if (isa::info(n.op).uses & isa::kStores) line("spu_store(ls, {}, r{});", address, n.rt);
    else line("r{} = spu_load(ls, {});", n.rt, address);
    return true;
}

}  // namespace nue::legacy::cell_spu::tool
