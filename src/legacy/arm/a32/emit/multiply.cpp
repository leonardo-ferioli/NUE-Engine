// Multiplications, and the additions of the ARMv5TE that stop at the ends of the range. With s a multiplication sets N and Z. The ARM7TDMI leaves something in C that ARM
// calls meaningless; here C stays as it was, as on the later processors.
#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

std::string half(int n, bool top) { return fmt::format("a32_{}(c.r[{}])", top ? "high" : "low", n); }

void flags(Writer& w, const Instr& i, const char* sign) {
    if (!i.s) return;
    if (w.live & kN) w.line("c.n = uint32_t(r >> {});", sign);
    if (w.live & kZ) w.line("c.z = r == 0;");
}
void product(Writer& w, const Instr& i, const std::string& value) {
    if (!i.s || !(w.live & (kN | kZ))) { w.line("c.r[{}] = {};", i.rd, value); return; }
    w.line("const uint32_t r = {};", value);
    w.line("c.r[{}] = r;", i.rd);
    flags(w, i, "31");
}
void long_product(Writer& w, const Instr& i, const std::string& value, bool adds) {
    w.line("const uint64_t r = {}{};", value, adds ? fmt::format(" + (uint64_t(c.r[{}]) << 32 | c.r[{}])", i.rd2, i.rd) : "");
    w.line("c.r[{}] = uint32_t(r);", i.rd);
    w.line("c.r[{}] = uint32_t(r >> 32);", i.rd2);
    flags(w, i, "63");
}

}  // namespace

bool emit_multiply(Writer& w, const Instr& i) {
    const auto unsigned_product = [&] { return fmt::format("uint64_t(c.r[{}]) * c.r[{}]", i.rm, i.rs); };
    const auto signed_product = [&] { return fmt::format("uint64_t(int64_t(int32_t(c.r[{}])) * int32_t(c.r[{}]))", i.rm, i.rs); };
    switch (i.op) {
        case Op::Mul: product(w, i, fmt::format("c.r[{}] * c.r[{}]", i.rm, i.rs)); return true;
        case Op::Mla: product(w, i, fmt::format("c.r[{}] * c.r[{}] + c.r[{}]", i.rm, i.rs, i.rn)); return true;
        case Op::Umull: long_product(w, i, unsigned_product(), false); return true;
        case Op::Umlal: long_product(w, i, unsigned_product(), true); return true;
        case Op::Smull: long_product(w, i, signed_product(), false); return true;
        case Op::Smlal: long_product(w, i, signed_product(), true); return true;

        // ---- v5te: halves of registers. The product fits; the addition behind it can overflow, which only the sticky flag tells
        case Op::Smul: w.line("c.r[{}] = uint32_t({} * {});", i.rd, half(i.rm, i.x), half(i.rs, i.y)); return true;
        case Op::Smla: w.line("c.r[{}] = a32_accumulate({} * {}, c.r[{}], c.q);", i.rd, half(i.rm, i.x), half(i.rs, i.y), i.rn); return true;
        case Op::Smulw: w.line("c.r[{}] = uint32_t(a32_mulw(c.r[{}], {}));", i.rd, i.rm, half(i.rs, i.y)); return true;
        case Op::Smlaw: w.line("c.r[{}] = a32_accumulate(a32_mulw(c.r[{}], {}), c.r[{}], c.q);", i.rd, i.rm, half(i.rs, i.y), i.rn); return true;
        case Op::Smlalxy: long_product(w, i, fmt::format("uint64_t(int64_t({} * {}))", half(i.rm, i.x), half(i.rs, i.y)), true); return true;

        case Op::Qadd: case Op::Qsub: case Op::Qdadd: case Op::Qdsub: {
            const char* const name = i.op == Op::Qadd ? "qadd" : i.op == Op::Qsub ? "qsub" : i.op == Op::Qdadd ? "qdadd" : "qdsub";
            w.line("c.r[{}] = a32_{}(c.r[{}], c.r[{}], c.q);", i.rd, name, i.rm, i.rn);
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a32
