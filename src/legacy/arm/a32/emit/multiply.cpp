#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {

bool emit_multiply(Writer& w, const Instr& i) {
    switch (i.op) {
        case Op::Mul: w.line("const uint32_t r = c.r[{}] * c.r[{}];", i.rm, i.rs); break;
        case Op::Mla: w.line("const uint32_t r = c.r[{}] * c.r[{}] + c.r[{}];", i.rm, i.rs, i.rn); break;
        case Op::Umull: case Op::Umlal: case Op::Smull: case Op::Smlal: {
            const bool is_signed = i.op == Op::Smull || i.op == Op::Smlal, adds = i.op == Op::Umlal || i.op == Op::Smlal;
            const std::string product = is_signed ? fmt::format("uint64_t(int64_t(int32_t(c.r[{}])) * int32_t(c.r[{}]))", i.rm, i.rs) : fmt::format("uint64_t(c.r[{}]) * c.r[{}]", i.rm, i.rs);
            w.line("const uint64_t r = {}{};", product, adds ? fmt::format(" + (uint64_t(c.r[{}]) << 32 | c.r[{}])", i.rd2, i.rd) : "");
            w.line("c.r[{}] = uint32_t(r); c.r[{}] = uint32_t(r >> 32);", i.rd, i.rd2);
            if (i.s && (w.live & kN)) w.line("c.n = uint32_t(r >> 63);");
            if (i.s && (w.live & kZ)) w.line("c.z = r == 0;");
            return true;
        }
        default: return false;
    }
    w.line("c.r[{}] = r;", i.rd);
    if (i.s && (w.live & kN)) w.line("c.n = r >> 31;");
    if (i.s && (w.live & kZ)) w.line("c.z = r == 0;");
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
