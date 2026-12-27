// Words to records (ps2/vu/decode.hpp). The numbers of the instructions are the hardware's; where they were read, the README says.
#include "nue_legacy/ps2/vu/timing.hpp"

namespace nue::legacy::ps2::vu {

namespace {

constexpr unsigned kX = 8, kY = 4, kZ = 2, kW = 1, kXyz = 14, kAll = 15;

constexpr int32_t with_sign(uint32_t v, unsigned bits) {
    const uint32_t sign = 1u << (bits - 1);
    return int32_t(((v & (2 * sign - 1)) ^ sign) - sign);
}
constexpr unsigned one_lane(unsigned lane) { return 8u >> lane; }

// ---------------------------------------------------------------------------------------------------- the upper word
struct Row {
    Upper upper = Upper::unknown;
    Operand operand = Operand::vector;
    bool to_acc = false;
    uint8_t places = 0;
};

// Bits 0 to 5 below 0x1C: seven operations with one lane of ft, which bits 0 and 1 name
constexpr Upper kByLane[7] = {Upper::add, Upper::sub, Upper::madd, Upper::msub, Upper::maximum, Upper::minimum, Upper::mul};
// 0x1C to 0x2F
constexpr Row kFunctions[20] = {
    {Upper::mul, Operand::q}, {Upper::maximum, Operand::i}, {Upper::mul, Operand::i}, {Upper::minimum, Operand::i},
    {Upper::add, Operand::q}, {Upper::madd, Operand::q}, {Upper::add, Operand::i}, {Upper::madd, Operand::i},
    {Upper::sub, Operand::q}, {Upper::msub, Operand::q}, {Upper::sub, Operand::i}, {Upper::msub, Operand::i},
    {Upper::add}, {Upper::madd}, {Upper::mul}, {Upper::maximum}, {Upper::sub}, {Upper::msub}, {Upper::opmsub}, {Upper::minimum},
};
// 0x3C to 0x3F lead to another table, by bits 6 to 10. Below 4 and at 6: one lane of ft, to the accumulator
constexpr Row kSecond[12][4] = {
    {{Upper::add, Operand::lane, true}, {Upper::add, Operand::lane, true}, {Upper::add, Operand::lane, true}, {Upper::add, Operand::lane, true}},
    {{Upper::sub, Operand::lane, true}, {Upper::sub, Operand::lane, true}, {Upper::sub, Operand::lane, true}, {Upper::sub, Operand::lane, true}},
    {{Upper::madd, Operand::lane, true}, {Upper::madd, Operand::lane, true}, {Upper::madd, Operand::lane, true}, {Upper::madd, Operand::lane, true}},
    {{Upper::msub, Operand::lane, true}, {Upper::msub, Operand::lane, true}, {Upper::msub, Operand::lane, true}, {Upper::msub, Operand::lane, true}},
    {{Upper::from_int, Operand::vector, false, 0}, {Upper::from_int, Operand::vector, false, 4}, {Upper::from_int, Operand::vector, false, 12}, {Upper::from_int, Operand::vector, false, 15}},
    {{Upper::to_int, Operand::vector, false, 0}, {Upper::to_int, Operand::vector, false, 4}, {Upper::to_int, Operand::vector, false, 12}, {Upper::to_int, Operand::vector, false, 15}},
    {{Upper::mul, Operand::lane, true}, {Upper::mul, Operand::lane, true}, {Upper::mul, Operand::lane, true}, {Upper::mul, Operand::lane, true}},
    {{Upper::mul, Operand::q, true}, {Upper::absolute}, {Upper::mul, Operand::i, true}, {Upper::clip}},
    {{Upper::add, Operand::q, true}, {Upper::madd, Operand::q, true}, {Upper::add, Operand::i, true}, {Upper::madd, Operand::i, true}},
    {{Upper::sub, Operand::q, true}, {Upper::msub, Operand::q, true}, {Upper::sub, Operand::i, true}, {Upper::msub, Operand::i, true}},
    {{Upper::add, Operand::vector, true}, {Upper::madd, Operand::vector, true}, {Upper::mul, Operand::vector, true}, {}},
    {{Upper::sub, Operand::vector, true}, {Upper::msub, Operand::vector, true}, {Upper::opmula, Operand::vector, true}, {Upper::nop}},
};

Row upper_row(uint32_t word) {
    const unsigned function = word & 63, index = word >> 6 & 31;
    if (function < 0x1C) return {kByLane[function >> 2], Operand::lane};
    if (function < 0x30) return kFunctions[function - 0x1C];
    if (function >= 0x3C && index < 12) return kSecond[index][function & 3];
    return {};
}

void decode_upper(Instruction& r) {
    const uint32_t w = r.upper_word;
    const Row row = upper_row(w);
    r.upper = row.upper;
    if (r.upper == Upper::nop || r.upper == Upper::unknown) return;
    r.operand = row.operand;
    r.to_acc = row.to_acc;
    r.places = row.places;
    r.dest = uint8_t(w >> 21 & 15);
    r.ft = uint8_t(w >> 16 & 31);
    r.fs = uint8_t(w >> 11 & 31);
    r.fd = r.to_acc ? uint8_t(0) : uint8_t(w >> 6 & 31);
    r.lane = r.operand == Operand::lane ? uint8_t(w & 3) : uint8_t(0);
    r.fmac = true;
    switch (r.upper) {
    case Upper::absolute: case Upper::to_int: case Upper::from_int:
        r.fd = r.ft;                                             // the field of ft names the register that they write
        r.ft = 0;
        r.reads.add_vf(r.fs, r.dest);
        break;
    case Upper::clip:
        r.fd = 0;
        r.dest = 0;
        r.reads.add_vf(r.fs, kXyz);
        r.reads.add_vf(r.ft, kW);
        break;
    case Upper::opmula: case Upper::opmsub:                      // three lanes, whatever the field says
        r.dest = kXyz;
        r.reads.add_vf(r.fs, kXyz);
        r.reads.add_vf(r.ft, kXyz);
        break;
    default:
        r.reads.add_vf(r.fs, r.dest);
        if (r.operand == Operand::vector) r.reads.add_vf(r.ft, r.dest);
        else if (r.operand == Operand::lane) r.reads.add_vf(r.ft, one_lane(r.lane));
        else r.ft = 0;
        break;
    }
    r.writes.add_vf(r.fd, r.dest);
}

// ---------------------------------------------------------------------------------------------------- the lower word
// Bits 25 to 31
Lower lower_main(unsigned code) {
    switch (code) {
    case 0x00: return Lower::lq;
    case 0x01: return Lower::sq;
    case 0x04: return Lower::ilw;
    case 0x05: return Lower::isw;
    case 0x08: return Lower::iaddiu;
    case 0x09: return Lower::isubiu;
    case 0x10: return Lower::fceq;
    case 0x11: return Lower::fcset;
    case 0x12: return Lower::fcand;
    case 0x13: return Lower::fcor;
    case 0x14: return Lower::fseq;
    case 0x15: return Lower::fsset;
    case 0x16: return Lower::fsand;
    case 0x17: return Lower::fsor;
    case 0x18: return Lower::fmeq;
    case 0x1A: return Lower::fmand;
    case 0x1B: return Lower::fmor;
    case 0x1C: return Lower::fcget;
    case 0x20: return Lower::b;
    case 0x21: return Lower::bal;
    case 0x24: return Lower::jr;
    case 0x25: return Lower::jalr;
    case 0x28: return Lower::ibeq;
    case 0x29: return Lower::ibne;
    case 0x2C: return Lower::ibltz;
    case 0x2D: return Lower::ibgtz;
    case 0x2E: return Lower::iblez;
    case 0x2F: return Lower::ibgez;
    default: return Lower::unknown;
    }
}
// Code 0x40: by bits 0 to 5, and for 0x3C to 0x3F by bits 6 to 10 as well
Lower lower_second(uint32_t w) {
    const unsigned function = w & 63, index = w >> 6 & 31;
    switch (function) {
    case 0x30: return Lower::iadd;
    case 0x31: return Lower::isub;
    case 0x32: return Lower::iaddi;
    case 0x34: return Lower::iand;
    case 0x35: return Lower::ior;
    default: break;
    }
    if (function < 0x3C) return Lower::unknown;
    constexpr Lower none = Lower::unknown;
    static constexpr Lower moves[5][4] = {
        {Lower::move, Lower::mr32, none, none},                                       // 0x0C
        {Lower::lqi, Lower::sqi, Lower::lqd, Lower::sqd},
        {Lower::div, Lower::sqrt, Lower::rsqrt, Lower::waitq},
        {Lower::mtir, Lower::mfir, Lower::ilwr, Lower::iswr},
        {Lower::rnext, Lower::rget, Lower::rinit, Lower::rxor},
    };
    static constexpr Lower outside[7][4] = {
        {Lower::mfp, none, none, none},                                               // 0x19
        {Lower::xtop, Lower::xitop, none, none},
        {Lower::xgkick, none, none, none},
        {Lower::esadd, Lower::ersadd, Lower::eleng, Lower::erleng},
        {Lower::eatanxy, Lower::eatanxz, Lower::esum, none},
        {Lower::esqrt, Lower::ersqrt, Lower::ercpr, Lower::waitp},
        {Lower::esin, Lower::eatan, Lower::eexp, none},
    };
    if (index >= 0x0C && index <= 0x10) return moves[index - 0x0C][function & 3];
    if (index >= 0x19) return outside[index - 0x19][function & 3];
    return Lower::unknown;
}

void decode_lower(Instruction& r) {
    const uint32_t w = r.lower_word;
    r.lower = w >> 25 == 0x40 ? lower_second(w) : lower_main(w >> 25);
    if (r.lower == Lower::unknown) return;
    r.lower_dest = uint8_t(w >> 21 & 15);
    r.lt = uint8_t(w >> 16 & 31);
    r.ls = uint8_t(w >> 11 & 31);
    r.ld = uint8_t(w >> 6 & 31);
    r.fsf = uint8_t(w >> 21 & 3);
    r.ftf = uint8_t(w >> 23 & 3);
    const int32_t imm11 = with_sign(w, 11), imm12 = int32_t((w >> 10 & 0x800) | (w & 0x7FF)), imm15 = int32_t((w >> 10 & 0x7800) | (w & 0x7FF)), imm24 = int32_t(w & 0xFFFFFF);

    // The number of an integer register has four bits; these cut a field to them, and note what is done with the register
    const auto vi = [](uint8_t& field) { field &= 15; return unsigned(field); };
    const auto reads_vi = [&](uint8_t& field) { r.reads.add_vi(vi(field)); };
    const auto calculates_vi = [&](uint8_t& field) { r.vi_written = uint8_t(vi(field)); r.vi_late = true; };
    const auto finds_vi = [&](uint8_t& field) { r.vi_written = uint8_t(vi(field)); };                  // from a flag: a branch sees it at once
    const auto loads_vi = [&](uint8_t& field) { r.vi_written = uint8_t(vi(field)); r.writes.add_vi(field); };
    const auto loads_vf = [&] { r.writes.add_vf(r.lt, r.lower_dest); };

    bool fmac = true;                                            // most of them; the others take it back below
    switch (r.lower) {
    case Lower::lq: r.immediate = imm11; [[fallthrough]];
    case Lower::mfir: reads_vi(r.ls); loads_vf(); break;
    case Lower::lqi: case Lower::lqd: reads_vi(r.ls); calculates_vi(r.ls); loads_vf(); break;
    case Lower::sq: r.immediate = imm11; reads_vi(r.lt); r.reads.add_vf(r.ls, r.lower_dest); break;
    case Lower::sqi: case Lower::sqd: reads_vi(r.lt); calculates_vi(r.lt); r.reads.add_vf(r.ls, r.lower_dest); break;
    case Lower::ilw: r.immediate = imm11; [[fallthrough]];
    case Lower::ilwr: reads_vi(r.ls); loads_vi(r.lt); break;
    case Lower::isw: r.immediate = imm11; [[fallthrough]];
    case Lower::iswr: reads_vi(r.ls); reads_vi(r.lt); fmac = false; break;

    case Lower::iaddiu: case Lower::isubiu: r.immediate = imm15; reads_vi(r.ls); calculates_vi(r.lt); fmac = false; break;
    case Lower::iaddi: r.immediate = with_sign(w >> 6, 5); reads_vi(r.ls); calculates_vi(r.lt); fmac = false; break;
    case Lower::iadd: case Lower::isub: case Lower::iand: case Lower::ior: reads_vi(r.ls); reads_vi(r.lt); calculates_vi(r.ld); fmac = false; break;

    case Lower::fceq: case Lower::fcand: case Lower::fcor: r.immediate = imm24; r.vi_written = 1; break;
    case Lower::fcset: r.immediate = imm24; break;
    case Lower::fcget: finds_vi(r.lt); break;
    case Lower::fseq: case Lower::fsand: case Lower::fsor: r.immediate = imm12; finds_vi(r.lt); break;
    case Lower::fsset: r.immediate = imm12; break;
    case Lower::fmeq: case Lower::fmand: case Lower::fmor: reads_vi(r.ls); finds_vi(r.lt); break;

    case Lower::b: r.immediate = imm11; fmac = false; break;
    case Lower::bal: r.immediate = imm11; calculates_vi(r.lt); fmac = false; break;
    case Lower::jr: reads_vi(r.ls); fmac = false; break;
    case Lower::jalr: reads_vi(r.ls); calculates_vi(r.lt); fmac = false; break;
    case Lower::ibeq: case Lower::ibne: r.immediate = imm11; reads_vi(r.ls); reads_vi(r.lt); fmac = false; break;
    case Lower::ibltz: case Lower::ibgtz: case Lower::iblez: case Lower::ibgez: r.immediate = imm11; reads_vi(r.ls); r.lt = 0; fmac = false; break;

    case Lower::move:
        if (r.lt == 0) { r.lower = Lower::nop; fmac = false; break; }                 // 0x8000033C, what assemblers write for "nothing"
        r.reads.add_vf(r.ls, r.lower_dest);
        loads_vf();
        break;
    case Lower::mr32:                                            // x from y, y from z, z from w, w from x
        r.reads.add_vf(r.ls, (r.lower_dest >> 1 | r.lower_dest << 3) & kAll);
        loads_vf();
        break;
    case Lower::mtir: r.reads.add_vf(r.ls, one_lane(r.fsf)); calculates_vi(r.lt); break;
    case Lower::rnext: case Lower::rget: case Lower::mfp: loads_vf(); break;
    case Lower::rinit: case Lower::rxor: r.reads.add_vf(r.ls, one_lane(r.fsf)); break;

    case Lower::div: case Lower::rsqrt: r.reads.add_vf(r.ls, one_lane(r.fsf)); [[fallthrough]];
    case Lower::sqrt:
        r.reads.add_vf(r.lt, one_lane(r.ftf));
        r.q_cycles = uint8_t(r.lower == Lower::rsqrt ? kRsqrtCycles : kDivCycles);
        r.waits_q = true;
        fmac = false;
        break;
    case Lower::waitq: r.waits_q = true; fmac = false; break;
    case Lower::waitp: r.waits_p = true; fmac = false; break;

    case Lower::xtop: case Lower::xitop: calculates_vi(r.lt); fmac = false; break;
    case Lower::xgkick: reads_vi(r.ls); fmac = false; break;

    case Lower::esadd: case Lower::ersadd: case Lower::eleng: case Lower::erleng: r.reads.add_vf(r.ls, kXyz); break;
    case Lower::eatanxy: r.reads.add_vf(r.ls, kX | kY); break;
    case Lower::eatanxz: r.reads.add_vf(r.ls, kX | kZ); break;
    case Lower::esum: r.reads.add_vf(r.ls, kAll); break;
    default: r.reads.add_vf(r.ls, one_lane(r.fsf)); break;       // the elementary functions of one number
    }
    if (const unsigned cycles = elementary_cycles(r.lower)) {
        r.p_cycles = uint8_t(cycles);
        r.waits_p = true;
        fmac = false;
    }
    r.fmac = fmac || (r.upper != Upper::nop && r.upper != Upper::unknown);
}

}  // namespace

Instruction decode(uint32_t lower_word, uint32_t upper_word) {
    Instruction r;
    r.lower_word = lower_word;
    r.upper_word = upper_word;
    r.end = (upper_word >> 30 & 1) != 0;
    r.release = (upper_word >> 29 & 1) != 0;
    r.debug = (upper_word >> 28 & 1) != 0;
    r.halt = (upper_word >> 27 & 1) != 0;
    decode_upper(r);
    if (upper_word >> 31) {
        r.lower = Lower::load_i;
        return r;
    }
    const RegisterSet upper_reads = r.reads, upper_writes = r.writes;
    r.reads = r.writes = RegisterSet{};
    decode_lower(r);
    r.conflict = r.fd != 0 && r.dest != 0 && (r.reads.lanes(r.fd) != 0 || r.writes.lanes(r.fd) != 0);
    for (unsigned n = 0; n < 2; ++n) {
        r.reads.vf[n] |= upper_reads.vf[n];
        r.writes.vf[n] |= upper_writes.vf[n];
    }
    return r;
}

}  // namespace nue::legacy::ps2::vu
