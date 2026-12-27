// Instructions with their operands in the assembler's order: as text, and from numbers.
#include "decode/spu_isa.hpp"

#include <cstdio>

namespace nue::legacy::cell_spu::isa {
namespace {
// One letter for an operand: t a b c registers, o a number and ($ra), i with a sign, u without, l an address, r one from here on, h where the branch of a hint is,
// n a channel, s a special register, z the code of a stop, F and S the scale of a conversion.
const char* operands(Shape shape) {
    switch (shape) {
        case Shape::TAB: case Shape::TABT: case Shape::TABX: case Shape::TABTX: case Shape::LX: case Shape::SX: return "tab";
        case Shape::TABC: return "tabc";
        case Shape::TA: case Shape::TAX: case Shape::BIL: case Shape::BIC: return "ta";
        case Shape::TAI: case Shape::TAN: case Shape::TAM: return "tai";
        case Shape::TAO: case Shape::LD: case Shape::SD: return "to";
        case Shape::TAF: return "taF";
        case Shape::TAS: return "taS";
        case Shape::TI: return "ti";
        case Shape::TU: case Shape::TTU: return "tu";
        case Shape::FR: return "t";
        case Shape::FW: case Shape::BI: return "a";
        case Shape::LA: case Shape::SA: case Shape::BAL: return "tl";
        case Shape::LR: case Shape::SR: case Shape::BRL: case Shape::BRC: return "tr";
        case Shape::HAB: return "ab";
        case Shape::HAI: return "ai";
        case Shape::BR: return "r";
        case Shape::BA: return "l";
        case Shape::HI: return "ha";
        case Shape::HA: return "hl";
        case Shape::HR: return "hr";
        case Shape::ST: return "z";
        case Shape::MF: return "ts";
        case Shape::MT: return "st";
        case Shape::CR: return "tn";
        case Shape::CW: return "nt";
        case Shape::None: case Shape::IR: case Shape::STD: case Shape::NO: return "";
    }
    return "";
}
bool to_register(Shape shape) { return shape == Shape::BI || shape == Shape::BIL || shape == Shape::BIC || shape == Shape::IR; }
constexpr int32_t kFromInteger = 155, kToInteger = 173;             // what the assembler takes the scale from
}  // namespace

std::string text(const Insn& n, uint32_t pc) {
    char piece[48];
    if (n.op == Op::illegal) {
        std::snprintf(piece, sizeof piece, ".long 0x%08X", unsigned(n.word));
        return piece;
    }
    const Info& i = info(n.op);
    std::string all = i.name;
    if (to_register(i.shape)) all += n.disables() ? "d" : n.enables() ? "e" : "";
    if (n.op == Op::hbr && (n.rb & 0x40)) all += "p";               // the bit that asks for the code to be fetched soon
    const char* between = " ";
    for (const char* kind = operands(i.shape); *kind; ++kind, between = ", ") {
        switch (*kind) {
            case 't': std::snprintf(piece, sizeof piece, "$%u", unsigned(n.rt)); break;
            case 'a': std::snprintf(piece, sizeof piece, "$%u", unsigned(n.ra)); break;
            case 'b': std::snprintf(piece, sizeof piece, "$%u", unsigned(n.rb)); break;
            case 'c': std::snprintf(piece, sizeof piece, "$%u", unsigned(n.rc)); break;
            case 'o': std::snprintf(piece, sizeof piece, "%d($%u)", int(n.imm), unsigned(n.ra)); break;
            case 'i': std::snprintf(piece, sizeof piece, "%d", int(n.imm)); break;
            case 'u': case 'z': std::snprintf(piece, sizeof piece, "0x%X", unsigned(n.imm)); break;
            case 'l': case 'r': std::snprintf(piece, sizeof piece, "0x%05X", unsigned(target(n, pc))); break;
            case 'h': std::snprintf(piece, sizeof piece, "0x%05X", unsigned((pc + uint32_t(int32_t(n.hint))) & 0x3FFFC)); break;
            case 'n': std::snprintf(piece, sizeof piece, "$ch%u", unsigned(n.ra)); break;
            case 's': std::snprintf(piece, sizeof piece, "$sp%u", unsigned(n.ra)); break;
            case 'F': std::snprintf(piece, sizeof piece, "%d", int(kFromInteger - n.imm)); break;
            case 'S': std::snprintf(piece, sizeof piece, "%d", int(kToInteger - n.imm)); break;
            default: piece[0] = 0; break;
        }
        all += between;
        all += piece;
    }
    return all;
}

std::optional<uint32_t> encode(Op op, std::span<const int32_t> given, uint8_t bits) {
    if (op == Op::illegal || size_t(op) >= kOps) return std::nullopt;
    const Info& i = info(op);
    Insn n;
    n.op = op;
    size_t next = 0;
    bool good = true;
    const auto take = [&]() -> int32_t {
        if (next < given.size()) return given[next++];
        good = false;
        return 0;
    };
    const auto take_register = [&]() -> uint8_t {
        const int32_t r = take();
        if (r < 0 || r > 127) good = false;
        return uint8_t(r & 127);
    };
    for (const char* kind = operands(i.shape); *kind; ++kind) {
        switch (*kind) {
            case 't': n.rt = take_register(); break;
            case 'a': case 'n': case 's': n.ra = take_register(); break;
            case 'b': n.rb = take_register(); break;
            case 'c': n.rc = take_register(); break;
            case 'o': n.imm = take(), n.ra = take_register(); break;
            case 'h': {
                const int32_t away = take();
                n.hint = int16_t(away);
                if (n.hint != away) good = false;
                break;
            }
            case 'F': n.imm = kFromInteger - take(); break;
            case 'S': n.imm = kToInteger - take(); break;
            default: n.imm = take(); break;
        }
    }
    if (i.shape == Shape::ST) n.ra = uint8_t(n.imm >> 7 & 0x7F), n.rt = uint8_t(n.imm & 0x7F);
    if (i.shape == Shape::HI) n.rb = uint8_t(n.hint >> 9 & 3), n.rt = uint8_t(n.hint >> 2 & 0x7F);
    if (bits) {
        if (to_register(i.shape)) n.rb = bits & (kEnable | kDisable);
        else good = false;
    }
    const uint32_t word = encode(n);
    const Insn back = decode(word);                                 // a number that did not fit is another one now
    if (!good || next != given.size() || back.imm != n.imm || back.hint != n.hint) return std::nullopt;
    return word;
}

}  // namespace nue::legacy::cell_spu::isa
