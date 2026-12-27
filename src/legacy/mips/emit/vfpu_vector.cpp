// The instructions of the vector unit that work on singles, pairs, triples and quads. Each is a function of its own name in ops/vfpu_*.hpp; here is which bits choose it, how many lanes it reads and writes, and what
// else is in its word.
//
//   0x18  bits 23-25: vadd vsub vsbn - - - - vdiv          0x19  vmul vdot vscl - vhdp vcrs vdet          0x1B  vcmp - vmin vmax - vscmp vsge vslt
//   0x34  bits 24-25 are 0: bits 19-23 choose a group and bits 16-18 one of its eight; 12 to 15 are vcst with its number in bits 16-20
//         bits 24-25 are 2: bits 21-23 choose vf2in vf2iz vf2iu vf2id vi2f, with the scale in bits 16-20, and vcmovt, vcmovf (bit 19), with the condition in bits 16-18
//         bits 24-25 are 3: vwbn, with the exponent in bits 16-23
#include "emit/vfpu.hpp"

namespace nue::legacy::mips::recomp::vfpu {

namespace {

class Writer {
public:
    Writer(Unit& u, const Instruction& i) : u_(u), i_(i), n(size(i)) {}

    std::string s(unsigned lanes) const { return get(vs(i_), lanes); }
    std::string t(unsigned lanes) const { return get(vt(i_), lanes); }
    // name(arguments, prefix) as an expression
    std::string call(const std::string& name, const std::string& arguments) const { return "ops::vfpu::" + name + "(" + arguments + prefix(u_, i_) + ")"; }
    bool write(const std::string& name, const std::string& arguments, unsigned lanes) const { put(u_, call(name, arguments), vd(i_), lanes); return true; }
    bool round(const std::string& name, const std::string& arguments, unsigned lanes) const { put_rounded(u_, call(name, arguments), vd(i_), lanes); return true; }
    // The shape of most: n lanes in, n lanes out
    bool one(const std::string& name) const { return write(name, count() + s(n), n); }
    bool two(const std::string& name) const { return write(name, count() + s(n) + ", " + t(n), n); }
    std::string count() const { return std::to_string(n) + ", "; }

private:
    Unit& u_;
    const Instruction& i_;

public:
    const unsigned n;
};

bool sums(Unit& u, const Instruction& i) {
    const Writer w(u, i);
    const std::string both = w.count() + w.s(w.n) + ", " + w.t(w.n);
    switch (i.word >> 23 & 7) {
    case 0: return w.round("vadd", both, w.n);
    case 1: return w.round("vsub", both, w.n);
    case 2: return w.write("vsbn", w.s(1) + ", " + w.t(1), 1);
    case 7: return w.round("vdiv", both, w.n);
    default: return false;
    }
}

bool products(Unit& u, const Instruction& i) {
    const Writer w(u, i);
    switch (i.word >> 23 & 7) {
    case 0: return w.round("vmul", w.count() + w.s(w.n) + ", " + w.t(w.n), w.n);
    case 1: return w.write("vdot", w.s(w.n) + ", " + w.t(w.n), 1);
    case 2: return w.round("vscl", w.count() + w.s(w.n) + ", " + w.t(1) + ", " + std::to_string(vt(i) >> 5), w.n);                // the row of the single
    case 4: return w.write("vhdp", w.count() + w.s(w.n) + ", " + w.t(w.n), 1);
    case 5: return w.round("vcrs", w.s(3) + ", " + w.t(3), 3);
    case 6: return w.write("vdet", w.s(2) + ", " + w.t(2), 1);
    default: return false;
    }
}

bool comparisons(Unit& u, const Instruction& i) {
    const Writer w(u, i);
    switch (i.word >> 23 & 7) {
    case 0: u.line("%s;", w.call("vcmp", "ctx, " + w.count() + std::to_string(i.word & 15) + ", " + w.s(w.n) + ", " + w.t(w.n)).c_str()); return true;
    case 2: return w.two("vmin");
    case 3: return w.two("vmax");
    case 5: return w.two("vscmp");
    case 6: return w.two("vsge");
    case 7: return w.two("vslt");
    default: return false;
    }
}

bool conversions(Unit& u, const Instruction& i) {
    const Writer w(u, i);
    const std::string low = std::to_string(i.word >> 16 & 31);
    switch (const unsigned mode = i.word >> 21 & 7; mode) {
    case 0: case 1: case 2: case 3: return w.write("vf2i", w.count() + std::to_string(mode) + ", " + low + ", " + w.s(w.n), w.n);
    case 4: return w.round("vi2f", w.count() + low + ", " + w.s(w.n), w.n);
    case 5:
        if (i.word >> 20 & 1) return false;
        return w.write("vcmov", "ctx, " + w.count() + (i.word >> 19 & 1 ? "false, " : "true, ") + std::to_string(i.word >> 16 & 7) + ", " + get(vd(i), w.n) + ", " + w.s(w.n), w.n);
    default: return false;
    }
}

bool one_operand(Unit& u, const Instruction& i) {
    const Writer w(u, i);
    const unsigned group = i.word >> 19 & 31, n = w.n;
    if (group >= 12 && group < 16) return w.write("vcst", w.count() + std::to_string(i.word >> 16 & 31), n);
    // What only comes in one size or two is asked for its size by the decoder: another one is no instruction
    switch (group << 3 | (i.word >> 16 & 7)) {
    case 0 << 3 | 0: return w.one("vmov");
    case 0 << 3 | 1: return w.one("vabs");
    case 0 << 3 | 2: return w.one("vneg");
    case 0 << 3 | 3: return w.write("vidt", w.count() + std::to_string(vd(i) & 3), n);
    case 0 << 3 | 4: return w.one("vsat0");
    case 0 << 3 | 5: return w.one("vsat1");
    case 0 << 3 | 6: return w.write("vzero", std::to_string(n), n);
    case 0 << 3 | 7: return w.write("vone", std::to_string(n), n);
    case 2 << 3 | 0: return w.one("vrcp");
    case 2 << 3 | 1: return w.one("vrsq");
    case 2 << 3 | 2: return w.one("vsin");
    case 2 << 3 | 3: return w.one("vcos");
    case 2 << 3 | 4: return w.one("vexp2");
    case 2 << 3 | 5: return w.one("vlog2");
    case 2 << 3 | 6: return w.one("vsqrt");
    case 2 << 3 | 7: return w.one("vasin");
    case 3 << 3 | 0: return w.one("vnrcp");
    case 3 << 3 | 2: return w.one("vnsin");
    case 3 << 3 | 4: return w.one("vrexp2");
    case 4 << 3 | 0: u.line("%s;", w.call("vrnds", "ctx, " + w.s(1)).c_str()); return true;
    case 4 << 3 | 1: case 4 << 3 | 2: case 4 << 3 | 3: return w.write("vrnd", "ctx, " + w.count() + std::to_string(i.word >> 16 & 7), n);                          // vrndi, vrndf1, vrndf2
    case 6 << 3 | 2: return w.write("vf2h", w.count() + w.s(n), n / 2);
    case 6 << 3 | 3: return w.write("vh2f", w.count() + w.s(n), 2 * n);
    case 6 << 3 | 6: return w.write("vsbz", w.s(1), 1);
    case 6 << 3 | 7: return w.write("vlgb", w.s(1), 1);
    case 7 << 3 | 0: return w.write("vuc2ifs", w.s(1), 4);
    case 7 << 3 | 1: return w.write("vc2i", w.s(1), 4);
    case 7 << 3 | 2: return w.write("vus2i", w.count() + w.s(n), 2 * n);
    case 7 << 3 | 3: return w.write("vs2i", w.count() + w.s(n), 2 * n);
    case 7 << 3 | 4: return w.write("vi2uc", w.s(4), 1);
    case 7 << 3 | 5: return w.write("vi2c", w.s(4), 1);
    case 7 << 3 | 6: return w.write("vi2us", w.count() + w.s(n), n / 2);
    case 7 << 3 | 7: return w.write("vi2s", w.count() + w.s(n), n / 2);
    case 8 << 3 | 0: return w.write("vsrt1", w.s(4), 4);
    case 8 << 3 | 1: return w.write("vsrt2", w.s(4), 4);
    case 8 << 3 | 2: return w.round("vbfy1", w.count() + w.s(n), n);
    case 8 << 3 | 3: return w.round("vbfy2", w.count() + w.s(n), n);
    case 8 << 3 | 4: return w.round("vocp", w.count() + w.s(n), n);
    case 8 << 3 | 5: return w.round("vsocp", w.count() + w.s(n), 2 * n);
    case 8 << 3 | 6: return w.write("vfad", w.s(n), 1);
    case 8 << 3 | 7: return w.write("vavg", w.count() + w.s(n), 1);
    case 9 << 3 | 0: return w.write("vsrt3", w.s(4), 4);
    case 9 << 3 | 1: return w.write("vsrt4", w.s(4), 4);
    case 9 << 3 | 2: return w.one("vsgn");
    case 11 << 3 | 1: return w.write("vt4444", w.s(4), 2);
    case 11 << 3 | 2: return w.write("vt5551", w.s(4), 2);
    case 11 << 3 | 3: return w.write("vt5650", w.s(4), 2);
    default: return false;
    }
}

}  // namespace

bool emit_vector(Unit& u, const Instruction& i) {
    switch (i.op()) {
    case 0x18: return sums(u, i);
    case 0x19: return products(u, i);
    case 0x1B: return comparisons(u, i);
    case 0x34:
        switch (i.word >> 24 & 3) {
        case 0: return one_operand(u, i);
        case 2: return conversions(u, i);
        case 3: {
            const Writer w(u, i);
            return w.write("vwbn", w.s(1) + ", " + std::to_string(i.word >> 16 & 255), 1);
        }
        default: return false;
        }
    case 0x37: {                                                                            // viim.s, vfim.s: the register is where vt is, the number below it
        const Writer w(u, i);
        const bool half = (i.word >> 23 & 1) != 0;
        put(u, half ? w.call("vfim", std::to_string(i.imm())) : w.call("viim", std::to_string(i.simm())), vt(i), 1);
        return true;
    }
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp::vfpu
