// The table of ops.inc, and going from a word to its fields and back.
#include "decode/spu_isa.hpp"

#include <array>

namespace nue::legacy::cell_spu::isa {
namespace {
constexpr uint16_t uses(Shape shape) {
    switch (shape) {
        case Shape::TAB: return kWritesT | kReadsA | kReadsB;
        case Shape::TABT: return kWritesT | kReadsA | kReadsB | kReadsT;
        case Shape::TABC: return kWritesT | kReadsA | kReadsB | kReadsC;
        case Shape::TA: case Shape::TAI: case Shape::TAO: case Shape::TAN: case Shape::TAM: case Shape::TAF: case Shape::TAS: return kWritesT | kReadsA;
        case Shape::TI: case Shape::TU: return kWritesT;
        case Shape::TTU: return kWritesT | kReadsT;
        case Shape::TABX: return kWritesT | kReadsA | kReadsB | kFpscr;
        case Shape::TABTX: return kWritesT | kReadsA | kReadsB | kReadsT | kFpscr;
        case Shape::TAX: return kWritesT | kReadsA | kFpscr;
        case Shape::FR: return kWritesT | kFpscr;
        case Shape::FW: return kReadsA | kFpscr;
        case Shape::LD: return kWritesT | kReadsA | kLoads;
        case Shape::LX: return kWritesT | kReadsA | kReadsB | kLoads;
        case Shape::LA: case Shape::LR: return kWritesT | kLoads;
        case Shape::SD: return kReadsT | kReadsA | kStores;
        case Shape::SX: return kReadsT | kReadsA | kReadsB | kStores;
        case Shape::SA: case Shape::SR: return kReadsT | kStores;
        case Shape::HAB: return kReadsA | kReadsB;
        case Shape::HAI: return kReadsA;
        case Shape::BR: case Shape::BA: return kBranches | kAlways;
        case Shape::BRL: case Shape::BAL: return kWritesT | kBranches | kAlways | kLinks;
        case Shape::BRC: return kReadsT | kBranches;
        case Shape::BI: return kReadsA | kBranches | kAlways | kIndirect;
        case Shape::BIL: return kWritesT | kReadsA | kBranches | kAlways | kIndirect | kLinks;
        case Shape::IR: return kBranches | kAlways;
        case Shape::BIC: return kReadsT | kReadsA | kBranches | kIndirect;
        case Shape::MF: case Shape::CR: return kWritesT;
        case Shape::MT: case Shape::CW: return kReadsT;
        case Shape::None: case Shape::HI: case Shape::HA: case Shape::HR: case Shape::ST: case Shape::STD: case Shape::NO: return 0;
    }
    return 0;
}
constexpr uint32_t opcode_bits(Format f) {
    switch (f) {
        case Format::RR: case Format::RI7: return 11;
        case Format::RI8: return 10;
        case Format::RI16: return 9;
        case Format::RI10: return 8;
        case Format::RI18: case Format::HB: return 7;
        case Format::RRR: return 4;
    }
    return 11;
}

constexpr std::array<Info, kOps> make_infos() {
    std::array<Info, kOps> all{};
    all[0] = {"", Format::RR, 0, Shape::None, 0};
    size_t n = 1;
#define SPU_OP(op, function, name, format, opcode, shape) all[n++] = {name, Format::format, opcode, Shape::shape, uses(Shape::shape)};
#include "decode/ops.inc"
    all[size_t(Op::bisled)].uses &= uint16_t(~kAlways);             // only when an event is waiting
    return all;
}
constexpr std::array<Info, kOps> kInfos = make_infos();

// An opcode shorter than 11 bits owns all the entries that begin with it. Two instructions in one entry would not compile.
constexpr std::array<Op, 2048> make_table() {
    std::array<Op, 2048> table{};
    for (size_t n = 1; n < kOps; ++n) {
        const uint32_t rest = 11 - opcode_bits(kInfos[n].format), first = uint32_t(kInfos[n].opcode) << rest;
        for (uint32_t k = 0; k < 1u << rest; ++k) {
            if (table[first + k] != Op::illegal) throw "two instructions with one opcode";
            table[first + k] = Op(n);
        }
    }
    return table;
}
constexpr std::array<Op, 2048> kTable = make_table();

constexpr int32_t with_sign(uint32_t v, uint32_t bits) {
    const uint32_t top = 1u << (bits - 1);
    return int32_t(((v & (2 * top - 1)) ^ top) - top);
}
constexpr int32_t hint_distance(uint32_t high, uint32_t low) { return with_sign(high << 7 | low, 9) * 4; }

// The number of an instruction from its field, which is `raw`.
constexpr int32_t number(Shape shape, uint32_t raw) {
    switch (shape) {
        case Shape::LD: case Shape::SD: return with_sign(raw, 10) * 16;
        case Shape::TAI: case Shape::HAI: return with_sign(raw, 10);
        case Shape::TAO: case Shape::TAM: return with_sign(raw, 7);
        case Shape::TI: return with_sign(raw, 16);
        case Shape::LR: case Shape::SR: case Shape::BR: case Shape::BRL: case Shape::BRC: case Shape::HR: return with_sign(raw, 16) * 4;
        case Shape::LA: case Shape::SA: case Shape::BA: case Shape::BAL: case Shape::HA: return int32_t(raw << 2);
        default: return int32_t(raw);                               // TAN, TAF, TAS, TU, TTU
    }
}
constexpr uint32_t field(Shape shape, int32_t imm) {
    switch (shape) {
        case Shape::LD: case Shape::SD: return uint32_t(imm >> 4);
        case Shape::LR: case Shape::SR: case Shape::BR: case Shape::BRL: case Shape::BRC: case Shape::HR:
        case Shape::LA: case Shape::SA: case Shape::BA: case Shape::BAL: case Shape::HA: return uint32_t(imm >> 2);
        default: return uint32_t(imm);
    }
}
}  // namespace

const Info& info(Op op) { return kInfos[size_t(op) < kOps ? size_t(op) : 0]; }

Insn decode(uint32_t word) {
    Insn n;
    n.word = word;
    n.op = kTable[word >> 21];
    n.rt = word & 0x7F, n.ra = word >> 7 & 0x7F, n.rb = word >> 14 & 0x7F;
    const Info& i = info(n.op);
    switch (i.format) {
        case Format::RR:
            if (i.shape == Shape::ST) n.imm = int32_t(word & 0x3FFF);
            if (i.shape == Shape::HI) n.hint = int16_t(hint_distance(n.rb & 3, n.rt));
            break;
        case Format::RRR: n.rc = n.rt, n.rt = word >> 21 & 0x7F; break;
        case Format::RI7: n.imm = number(i.shape, word >> 14 & 0x7F); break;
        case Format::RI8: n.imm = number(i.shape, word >> 14 & 0xFF); break;
        case Format::RI10: n.imm = number(i.shape, word >> 14 & 0x3FF); break;
        case Format::RI16: n.imm = number(i.shape, word >> 7 & 0xFFFF); break;
        case Format::RI18: n.imm = number(i.shape, word >> 7 & 0x3FFFF); break;
        case Format::HB:
            n.imm = number(i.shape, word >> 7 & 0xFFFF);
            n.hint = int16_t(hint_distance(word >> 23 & 3, n.rt));
            break;
    }
    return n;
}

uint32_t encode(const Insn& n) {
    if (n.op == Op::illegal || size_t(n.op) >= kOps) return 0;
    const Info& i = info(n.op);
    const uint32_t opcode = uint32_t(i.opcode) << (32 - opcode_bits(i.format)), rt = n.rt & 0x7F, ra = uint32_t(n.ra & 0x7F) << 7, number = field(i.shape, n.imm);
    switch (i.format) {
        case Format::RR: return opcode | uint32_t(n.rb & 0x7F) << 14 | ra | rt;
        case Format::RRR: return opcode | rt << 21 | uint32_t(n.rb & 0x7F) << 14 | ra | (n.rc & 0x7F);
        case Format::RI7: return opcode | (number & 0x7F) << 14 | ra | rt;
        case Format::RI8: return opcode | (number & 0xFF) << 14 | ra | rt;
        case Format::RI10: return opcode | (number & 0x3FF) << 14 | ra | rt;
        case Format::RI16: return opcode | (number & 0xFFFF) << 7 | rt;
        case Format::RI18: return opcode | (number & 0x3FFFF) << 7 | rt;
        case Format::HB: {
            const uint32_t away = uint32_t(n.hint >> 2) & 0x1FF;
            return opcode | (away >> 7) << 23 | (number & 0xFFFF) << 7 | (away & 0x7F);
        }
    }
    return 0;
}

uint32_t target(const Insn& n, uint32_t pc) {
    switch (info(n.op).shape) {
        case Shape::LA: case Shape::SA: case Shape::BA: case Shape::BAL: case Shape::HA: return uint32_t(n.imm) & 0x3FFFC;
        default: return (pc + uint32_t(n.imm)) & 0x3FFFC;
    }
}

}  // namespace nue::legacy::cell_spu::isa
