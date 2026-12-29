// Lanes that go somewhere else as they are: between registers of both kinds, and to another place of the same one.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {
namespace {

// Bits 20 to 16 of dup, ins, umov and smov: the lowest 1 says how large a lane is, and the bits above it are its number.
struct Lane { uint32_t size, number; };
Lane lane(uint32_t field) {
    const uint32_t size = uint32_t(__builtin_ctz(field | 32));
    return {size, field >> (size + 1)};
}

void permute(Writer& w, const Insn& i, const char* name) {
    const uint32_t size = i.bits(23, 22);
    if (size == 3 && !full(i)) return w.refuse(i, kNoPair);
    w.line("c.v[{}] = a64_{}{}(c.v[{}], c.v[{}]);", rd(i), name, shape(i, false, size), rn(i), rm(i));
}
void turn(Writer& w, const Insn& i, const char* name, uint32_t below) {
    const uint32_t size = i.bits(23, 22);
    if (size >= below) return w.refuse(i, kNoSize);
    w.line("c.v[{}] = a64_{}{}(c.v[{}]);", rd(i), name, shape(i, false, size), rn(i));
}

}  // namespace

bool emit_moves(Writer& w, const Insn& i) {
    using enum A64Op;
    const uint32_t d = rd(i), n = rn(i);
    const Lane from = lane(i.bits(20, 16));
    switch (i.op()) {
        case UZP1: permute(w, i, "uzp1"); return true;
        case UZP2: permute(w, i, "uzp2"); return true;
        case ZIP1: permute(w, i, "zip1"); return true;
        case ZIP2: permute(w, i, "zip2"); return true;
        case TRN1: permute(w, i, "trn1"); return true;
        case TRN2: permute(w, i, "trn2"); return true;
        case REV64_asimd: turn(w, i, "rev64", 3); return true;
        case REV32_asimd: turn(w, i, "rev32", 2); return true;
        case REV16_asimd: turn(w, i, "rev16", 1); return true;
        case EXT: {
            const uint32_t by = i.bits(14, 11);
            if (!full(i) && by > 7) w.refuse(i, "it begins behind the first operand");
            else w.line("c.v[{}] = a64_ext<{}, {}>(c.v[{}], c.v[{}]);", d, by, full(i) ? 16 : 8, n, rm(i));
            return true;
        }
        case DUP_elt_1: case DUP_elt_2: case DUP_gen: case INS_gen: case INS_elt: case UMOV: case SMOV: break;
        default: return false;
    }

    const std::string type = kind(false, from.size);
    if (from.size > 3) return w.refuse(i, kNoSize), true;
    switch (i.op()) {
        case DUP_elt_1: w.line("c.v[{}] = a64_lane<{}>(c.v[{}], {});", d, type, n, from.number); break;
        case DUP_elt_2:
            if (from.size == 3 && !full(i)) w.refuse(i, kNoPair);
            else w.line("c.v[{}] = a64_dup_lane{}(c.v[{}], {});", d, shape(false, from.size, lanes(i, from.size)), n, from.number);
            break;
        case DUP_gen:
            if (from.size == 3 && !full(i)) w.refuse(i, kNoPair);
            else w.line("c.v[{}] = a64_dup{}({}({}));", d, shape(false, from.size, lanes(i, from.size)), type, w.x(n));
            break;
        case INS_gen: w.line("c.v[{0}] = a64_with<{1}>(c.v[{0}], {2}, {1}({3}));", d, type, from.number, w.x(n)); break;
        case INS_elt: w.line("c.v[{0}] = a64_with<{1}>(c.v[{0}], {2}, a64_lane<{1}>(c.v[{3}], {4}));", d, type, from.number, n, i.bits(14, 11) >> from.size); break;
        case UMOV:                                                                               // to w, but for a lane of 64 bits
            if ((from.size == 3) != full(i)) w.refuse(i, kReserved);
            else w.set(true, d, fmt::format("a64_lane<{}>(c.v[{}], {})", type, n, from.number));
            break;
        default:
            if (from.size == 3 || (from.size == 2 && !full(i))) w.refuse(i, kReserved);
            else w.set(full(i), d, fmt::format("{}(a64_lane<{}>(c.v[{}], {}))", full(i) ? "int64_t" : "int32_t", kind(true, from.size), n, from.number));
            break;
    }
    return true;
}

}  // namespace nue::legacy::arm::tool::a64::simd
