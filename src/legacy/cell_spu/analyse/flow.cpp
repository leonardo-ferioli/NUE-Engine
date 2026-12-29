#include "analyse/flow.hpp"

#include "nue_legacy/cell_spu/host.hpp"

namespace nue::legacy::cell_spu::tool {
using isa::Op;
using isa::Shape;

bool wrong_channel(const isa::Insn& n) { return n.op == Op::rdch ? n.ra == WrSRR0 : n.op == Op::wrch && (n.ra == RdMachStat || n.ra == RdSRR0); }

bool leads_away(const Unit& u, const isa::Insn& n, uint32_t address) {
    const Shape shape = isa::info(n.op).shape;
    return u.options.outside.contains(isa::target(n, address)) || (u.options.relocatable && (shape == Shape::BA || shape == Shape::BAL));
}

Flow flow(const Unit& u, const isa::Insn& n, uint32_t address) {
    switch (isa::info(n.op).shape) {
        case Shape::BR: case Shape::BA: return isa::target(n, address) == address && !leads_away(u, n, address) ? Flow::Stay : Flow::Jump;
        case Shape::BRC: return Flow::Branch;
        case Shape::BRL: case Shape::BAL: {
            const uint32_t to = isa::target(n, address);
            if (leads_away(u, n, address)) return Flow::Call;
            return to == address ? Flow::Stay : to == next(address) ? Flow::ReadPlace : Flow::Call;
        }
        case Shape::BI: return Flow::Register;
        case Shape::BIC: return Flow::RegisterBranch;
        case Shape::BIL: return n.op == Op::bisled ? Flow::EventCall : Flow::RegisterCall;
        case Shape::IR: return Flow::Return;
        case Shape::ST: case Shape::STD: return Flow::Stop;
        default: return n.op == Op::illegal || wrong_channel(n) ? Flow::Illegal : Flow::Next;
    }
}

}  // namespace nue::legacy::cell_spu::tool
