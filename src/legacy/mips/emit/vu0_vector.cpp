// The vector operations of coprocessor 2: sums and products with their flags, the divider, conversions, moves between lanes, random numbers. What they give is written in ops/vu0.hpp.
#include "emit/vu0.hpp"

#include <cstdio>

namespace nue::legacy::mips::recomp::vu0 {

namespace {

// vf[n] = value, in the lanes of the instruction. Register 0 is a constant: `keep` says that the value has effects of its own, and is written without a place for it.
bool result(Unit& u, const Instruction& i, unsigned n, const std::string& value, bool keep = false) {
    if (n) u.line("ops::vu0::put<%u>(%s, %s);", dest(i), vf(n).c_str(), value.c_str());
    else if (keep) u.line("%s;", value.c_str());
    return true;
}

// The operations with two operands, for both tables. The second operand by the index: a lane of ft for every lane below 0x1C, then Q, I, or ft itself.
struct Row { unsigned first, last; const char* name; };
constexpr Row kRows[] = {
    {0x00, 0x03, "add"}, {0x04, 0x07, "sub"}, {0x08, 0x0B, "madd"}, {0x0C, 0x0F, "msub"}, {0x18, 0x1C, "mul"}, {0x1E, 0x1E, "mul"}, {0x20, 0x20, "add"}, {0x21, 0x21, "madd"}, {0x22, 0x22, "add"},
    {0x23, 0x23, "madd"}, {0x24, 0x24, "sub"}, {0x25, 0x25, "msub"}, {0x26, 0x26, "sub"}, {0x27, 0x27, "msub"}, {0x28, 0x28, "add"}, {0x29, 0x29, "madd"}, {0x2A, 0x2A, "mul"}, {0x2C, 0x2C, "sub"},
    {0x2D, 0x2D, "msub"},
};
std::string second_operand(const Instruction& i, unsigned index) {
    if (index < 0x1C) return "ops::vu0::all(" + lane(i.ft(), index & 3) + ")";
    if (index >= 0x28) return vf(i.ft());
    const bool q = index < 0x20 ? index == 0x1C : (index & 2) == 0;                       // mulq; then addq maddq addi maddi subq msubq subi msubi
    return q ? "ops::vu0::all(ctx.vu_q.u32)" : "ops::vu0::all(ctx.vu_i.u32)";
}

bool sums(Unit& u, const Instruction& i, const Operation& operation) {
    std::string name, second;
    if (operation.index == 0x2E) {
        name = operation.second ? "opmula" : "opmsub";
        second = vf(i.ft());
    } else {
        for (const Row& r : kRows) if (operation.index >= r.first && operation.index <= r.last) name = r.name;
        second = second_operand(i, operation.index);
    }
    char head[64];
    std::snprintf(head, sizeof head, "ops::vu0::%s<%u, %s>(ctx, ", name.c_str(), dest(i), flags_are_seen(u, i) ? "true" : "false");
    const std::string value = head + vf(i.fs()) + ", " + second + ")";
    if (!operation.second) return result(u, i, i.fd(), value, true);
    u.line("ops::vu0::put_acc<%u>(ctx, %s);", dest(i), value.c_str());
    return true;
}

// The first table's others: maximum and minimum.
bool first(Unit& u, const Instruction& i, unsigned index) {
    const auto two = [&](const char* name, const std::string& second) { return result(u, i, i.fd(), std::string("ops::vu0::") + name + "(" + vf(i.fs()) + ", " + second + ")"); };
    if (index >= 0x10 && index <= 0x17) return two(index < 0x14 ? "maximum" : "minimum", "ops::vu0::all(" + lane(i.ft(), index & 3) + ")");
    switch (index) {
    case 0x1D: return two("maximum", "ops::vu0::all(ctx.vu_i.u32)");
    case 0x1F: return two("minimum", "ops::vu0::all(ctx.vu_i.u32)");
    case 0x2B: return two("maximum", vf(i.ft()));
    case 0x2F: return two("minimum", vf(i.ft()));
    default: return false;
    }
}

// The second table's others. Results go to ft, or to a register of their own.
bool second(Unit& u, const Instruction& i, unsigned index) {
    const std::string s = lane(i.fs(), lane_of_fs(i)), t = lane(i.ft(), lane_of_ft(i));
    const auto one = [&](const std::string& name) { return result(u, i, i.ft(), "ops::vu0::" + name + "(" + vf(i.fs()) + ")"); };
    static constexpr unsigned places[4] = {0, 4, 12, 15};
    if (index >= 0x10 && index <= 0x13) return one("from_int<" + number(places[index & 3]) + ">");                       // vitof
    if (index >= 0x14 && index <= 0x17) return one("to_int<" + number(places[index & 3]) + ">");                         // vftoi
    switch (index) {
    case 0x1D: return one("absolute");
    case 0x1F: u.line("ctx.vu_clip = ops::ee_float::clip(ctx.vu_clip, %s.u32, %s);", vf(i.fs()).c_str(), lane(i.ft(), 3).c_str()); return true;       // vclipw
    case 0x2F: return true;                                                                                                // vnop
    case 0x30: return result(u, i, i.ft(), vf(i.fs()));                                                                   // vmove
    case 0x31: return one("rotated");                                                                                     // vmr32
    case 0x38: u.line("ops::vu0::div(ctx, %s, %s);", s.c_str(), t.c_str()); return true;
    case 0x39: u.line("ops::vu0::sqrt(ctx, %s);", t.c_str()); return true;
    case 0x3A: u.line("ops::vu0::rsqrt(ctx, %s, %s);", s.c_str(), t.c_str()); return true;
    case 0x3B: return true;                                                                                                // vwaitq: Q is there
    case 0x3C: if (i.ft() & 15) u.line("%s = uint16_t(%s);", vi(i.ft()).c_str(), s.c_str()); return true;                  // vmtir
    case 0x3D: return result(u, i, i.ft(), "ops::vu0::all(uint32_t(int32_t(int16_t(" + vi(i.fs()) + "))))");               // vmfir
    case 0x40: u.line("ctx.vu_r = ops::ee_float::random_next(ctx.vu_r);"); return result(u, i, i.ft(), "ops::vu0::all(ctx.vu_r)");                    // vrnext
    case 0x41: return result(u, i, i.ft(), "ops::vu0::all(ctx.vu_r)");                                                    // vrget
    case 0x42: u.line("ctx.vu_r = ops::ee_float::random_from(%s);", s.c_str()); return true;                               // vrinit
    case 0x43: u.line("ctx.vu_r = ops::ee_float::random_from(ctx.vu_r ^ %s);", s.c_str()); return true;                    // vrxor
    default: return false;
    }
}

}  // namespace

bool emit_vector(Unit& u, const Instruction& i) {
    const Operation operation(i);
    if (operation.sums()) return sums(u, i, operation);
    return operation.second ? second(u, i, operation.index) : first(u, i, operation.index);
}

}  // namespace nue::legacy::mips::recomp::vu0
