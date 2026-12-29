// A small assembler of the RSX's vertex and fragment programs, for tests. It writes the encodings from their description, with its own numbers, and shares nothing with the
// decoders of src/legacy/ps3/gfx/shaders: what both get wrong they would have to get wrong twice.
//
//   using namespace rsx_asm;
//   VertexProgram p;
//   p.vec(vp::DP4, O(vp::HPOS, "x"), v(0), c(0));
//   p.vec(vp::MUL, R(1, "xyz"), v(0), c(4).x()).with(vp::RSQ, R(3, "w"), abs(R(3).x()));     // one slot, both units
//   p.jump(vp::BRI, "again").when(NE, "x");
//   p.end();                                                       // the last slot is the program's last
//   std::vector<std::array<uint32_t, 4>> words = p.words();
//
//   FragmentProgram f;
//   f.op(fp::TEX, H(0), f_in(fp::TEX0)).unit(3);
//   f.op(fp::MUL, H(0, "xyz"), H(0), k(1, 0.5f, 0, 1)).sat();     // the constant lies behind the instruction
//   f.end();
//   std::vector<uint8_t> memory = f.bytes();                       // as the RSX reads it
#pragma once
#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace rsx_asm {

enum Condition : uint32_t { FL = 0, LT = 1, EQ = 2, LE = 3, GT = 4, NE = 5, GE = 6, TR = 7 };

namespace vp {
enum Vec : uint32_t {
    MOV = 1, MUL = 2, ADD = 3, MAD = 4, DP3 = 5, DPH = 6, DP4 = 7, DST = 8, MIN = 9, MAX = 10, SLT = 11, SGE = 12, ARL = 13, FRC = 14, FLR = 15, SEQ = 16, SFL = 17, SGT = 18, SLE = 19,
    SNE = 20, STR = 21, SSG = 22, ARR = 23, ARA = 24, TXL = 25,
};
enum Sca : uint32_t {
    SMOV = 1, RCP = 2, RCC = 3, RSQ = 4, EXP = 5, LOG = 6, LIT = 7, BRA = 8, BRI = 9, CAL = 10, CLI = 11, RET = 12, LG2 = 13, EX2 = 14, SIN = 15, COS = 16, BRB = 17, CLB = 18, PSH = 19,
    POP = 20,
};
enum Out : uint32_t { HPOS = 0, COL0 = 1, COL1 = 2, BFC0 = 3, BFC1 = 4, FOGC = 5, PSIZ = 6, TEX0 = 7, TEX8 = 15 };
}  // namespace vp
namespace fp {
enum Op : uint32_t {
    NOP = 0x00, MOV = 0x01, MUL = 0x02, ADD = 0x03, MAD = 0x04, DP3 = 0x05, DP4 = 0x06, DST = 0x07, MIN = 0x08, MAX = 0x09, SLT = 0x0A, SGE = 0x0B, SLE = 0x0C, SGT = 0x0D, SNE = 0x0E,
    SEQ = 0x0F, FRC = 0x10, FLR = 0x11, KIL = 0x12, PK4 = 0x13, UP4 = 0x14, DDX = 0x15, DDY = 0x16, TEX = 0x17, TXP = 0x18, TXD = 0x19, RCP = 0x1A, RSQ = 0x1B, EX2 = 0x1C, LG2 = 0x1D,
    LIT = 0x1E, LRP = 0x1F, STR = 0x20, SFL = 0x21, COS = 0x22, SIN = 0x23, PK2 = 0x24, UP2 = 0x25, POW = 0x26, PKB = 0x27, UPB = 0x28, PK16 = 0x29, UP16 = 0x2A, BEM = 0x2B, PKG = 0x2C,
    UPG = 0x2D, DP2A = 0x2E, TXL = 0x2F, TXB = 0x31, TEXBEM = 0x33, TXPBEM = 0x34, BEMLUM = 0x35, RFL = 0x36, TIMESWTEX = 0x37, DP2 = 0x38, NRM = 0x39, DIV = 0x3A, DIVSQ = 0x3B, LIF = 0x3C,
    BRK = 0x40, CAL = 0x41, IFE = 0x42, LOOP = 0x43, REP = 0x44, RET = 0x45,
};
enum In : uint32_t { WPOS = 0, COL0 = 1, COL1 = 2, FOGC = 3, TEX0 = 4, FACING = 14 };
enum Precision : uint32_t { Full = 0, Half = 1, Fixed12 = 2, Fixed9 = 3, Saturated = 4 };
enum Scale : uint32_t { Times2 = 1, Times4 = 2, Times8 = 3, By2 = 5, By4 = 6, By8 = 7 };
}  // namespace fp

inline uint32_t component(char c) { return c == 'x' ? 0 : c == 'y' ? 1 : c == 'z' ? 2 : 3; }
inline std::array<uint32_t, 4> swizzle_of(const std::string& s) {              // one letter goes for all four; behind the last given one it goes on with that one
    std::array<uint32_t, 4> r{};
    for (uint32_t i = 0; i < 4; ++i) r[i] = component(i < s.size() ? s[i] : s.back());
    return r;
}
inline uint32_t mask_of(const std::string& s) { uint32_t m = 0; for (const char c : s) m |= 1u << component(c); return m; }      // bit 0: x

// A register, as a source or as a destination.
struct Operand {
    enum What : uint32_t { Nothing, Temp, HalfTemp, Input, Constant, Output };
    What what = Nothing;
    uint32_t index = 0, mask = 15;
    std::array<uint32_t, 4> swizzle{0, 1, 2, 3};
    bool negative = false, absolute = false;
    bool indexed = false;                                                      // by an address register, or by the loop counter
    uint32_t address = 0, address_part = 0, precision = 0;
    std::array<float, 4> value{};                                              // of a fragment program's constant

    Operand sw(const std::string& s) const { Operand r = *this; r.swizzle = swizzle_of(s); return r; }
    Operand x() const { return sw("x"); }
    Operand y() const { return sw("y"); }
    Operand z() const { return sw("z"); }
    Operand w() const { return sw("w"); }
    Operand operator-() const { Operand r = *this; r.negative = !r.negative; return r; }
    Operand as(uint32_t p) const { Operand r = *this; r.precision = p; return r; }       // fp::Precision
    Operand by(uint32_t reg, char part) const { Operand r = *this; r.indexed = true; r.address = reg; r.address_part = component(part); return r; }      // c(4).by(0, 'x'): c[A0.x + 4]
    bool operator==(const Operand&) const = default;
};
inline Operand abs(Operand o) { o.absolute = true; return o; }
inline Operand make(Operand::What what, uint32_t index, const std::string& mask = "xyzw") { Operand o; o.what = what; o.index = index; o.mask = mask_of(mask); return o; }
inline Operand R(uint32_t n, const std::string& mask = "xyzw") { return make(Operand::Temp, n, mask); }
inline Operand H(uint32_t n, const std::string& mask = "xyzw") { return make(Operand::HalfTemp, n, mask); }
inline Operand A(uint32_t n, const std::string& mask = "xyzw") { return make(Operand::Temp, n, mask); }          // where ARL and its relatives write
inline Operand O(uint32_t n, const std::string& mask = "xyzw") { return make(Operand::Output, n, mask); }
inline Operand RC(const std::string& mask = "xyzw") { return make(Operand::Nothing, 0, mask); }                     // only the condition register
inline Operand v(uint32_t n) { return make(Operand::Input, n); }
inline Operand c(uint32_t n) { return make(Operand::Constant, n); }
inline Operand f_in(uint32_t n) { return make(Operand::Input, n); }
inline Operand f_tex_at(int32_t displacement) { Operand o = make(Operand::Input, fp::TEX0); o.indexed = true; o.address = uint32_t(displacement) & 0x7FF; return o; }
inline Operand k(float x, float y, float z, float w) { Operand o = make(Operand::Constant, 0); o.value = {x, y, z, w}; return o; }
inline Operand k(float x) { return k(x, x, x, x); }

class VertexProgram {
public:
    using Slot = std::array<uint32_t, 4>;

    // The vector unit's operation, in a slot of its own.
    VertexProgram& vec(uint32_t op, const Operand& to, const Operand& a = {}, const Operand& b = {}, const Operand& third = {}) { fresh(); return vector(op, to, a, b, third); }
    // The scalar unit's in a slot of its own; with() puts it beside the vector operation of the last slot. It reads the slot's third
    // source, which ADD and MAD need themselves: beside one of them both read the same.
    VertexProgram& sca(uint32_t op, const Operand& to, const Operand& a = {}) { fresh(); return with(op, to, a); }
    VertexProgram& with(uint32_t op, const Operand& to, const Operand& a = {}) {
        Slot& s = slots_.back();
        s[1] |= op << 27;
        if (a.what != Operand::Nothing) source(2, a);
        s[3] |= turned(to.mask) << 17;
        if (to.what == Operand::Temp) put(s[3], 7, 6, to.index);
        if (to.what == Operand::Output) { put(s[3], 2, 5, to.index); s[0] &= ~(1u << 30); }
        return *this;
    }
    // A branch, a call (to a label) or a return, in a slot of its own; branch() puts it beside the vector operation before it.
    VertexProgram& jump(uint32_t op, const std::string& label = "") { fresh(); return branch(op, label); }
    VertexProgram& branch(uint32_t op, const std::string& label = "") {
        slots_.back()[1] |= op << 27;
        if (!label.empty()) jumps_[slots_.size() - 1] = label;
        else if (op != vp::BRA) aim(slots_.back(), 0);
        return *this;
    }
    VertexProgram& label(const std::string& name) { labels_[name] = uint32_t(slots_.size()); return *this; }
    // ---- about the last slot
    VertexProgram& when(uint32_t condition, const std::string& swizzle = "xyzw", uint32_t reg = 0) {
        Slot& s = slots_.back();
        const auto parts = swizzle_of(swizzle);
        put(s[0], 10, 3, condition);
        s[0] |= 1u << 13;
        for (uint32_t i = 0; i < 4; ++i) put(s[0], 8 - 2 * i, 2, parts[i]);
        put(s[0], 25, 1, reg);
        return *this;
    }
    VertexProgram& cc(uint32_t reg = 0) { slots_.back()[0] |= 1u << 14; put(slots_.back()[0], 25, 1, reg); return *this; }          // sets the condition register
    VertexProgram& sat() { slots_.back()[0] |= 1u << 26; return *this; }
    VertexProgram& address(uint32_t reg, char part = 'x') { put(slots_.back()[0], 24, 1, reg); put(slots_.back()[0], 0, 2, component(part)); return *this; }     // of ARA, PSH, POP, BRA
    VertexProgram& boolean(uint32_t bit, bool sense) { put(slots_.back()[3], 23, 5, bit); put(slots_.back()[3], 28, 1, sense); return *this; }                      // of BRB, CLB
    VertexProgram& unit(uint32_t n) { put(slots_.back()[2], 8, 2, n); return *this; }                                                                              // of TXL
    VertexProgram& end() { slots_.back()[3] |= 1; return *this; }

    uint32_t size() const { return uint32_t(slots_.size()); }
    uint32_t place(const std::string& name) const { return labels_.at(name); }
    std::vector<Slot> words(uint32_t base = 0) const {                         // base: the slot at which the program will lie
        std::vector<Slot> all = slots_;
        for (const auto& [at, name] : jumps_) aim(all[at], labels_.at(name) + base);
        return all;
    }

private:
    static void put(uint32_t& word, uint32_t low, uint32_t bits, uint32_t value) { const uint32_t m = ((1u << bits) - 1) << low; word = (word & ~m) | (value << low & m); }
    static uint32_t turned(uint32_t m) { return (m & 1) << 3 | (m & 2) << 1 | (m & 4) >> 1 | (m & 8) >> 3; }                 // x is the highest of the four
    static void aim(Slot& s, uint32_t to) { put(s[3], 29, 3, to); put(s[2], 0, 6, to >> 3); put(s[0], 23, 1, to >> 9); }

    void fresh() {
        constexpr uint32_t kIdle = 0x1B02;                                    // attribute 0, as compilers leave it
        slots_.push_back({63u << 15 | 7u << 10 | 1u << 6 | 2u << 4 | 3u << 2, kIdle >> 9, (kIdle & 0x1FF) << 23 | kIdle << 6 | kIdle >> 11, (kIdle & 0x7FF) << 21 | 63u << 7 | 31u << 2});
    }
    VertexProgram& vector(uint32_t op, const Operand& to, const Operand& a, const Operand& b, const Operand& third) {
        Slot& s = slots_.back();
        s[1] |= op << 22;
        if (a.what != Operand::Nothing) source(0, a);
        // ADD takes its second number from the third source.
        if (b.what != Operand::Nothing) source(op == vp::ADD ? 2 : 1, b);
        if (third.what != Operand::Nothing) source(2, third);
        s[3] |= turned(to.mask) << 13;
        if (to.what == Operand::Temp) put(s[0], 15, 6, to.index);
        if (to.what == Operand::Output) { put(s[3], 2, 5, to.index); s[0] |= 1u << 30; }
        return *this;
    }
    void source(uint32_t n, const Operand& o) {
        Slot& s = slots_.back();
        const uint32_t type = o.what == Operand::Temp ? 1 : o.what == Operand::Input ? 2 : 3;
        uint32_t bits = type | (type == 1 ? o.index << 2 : 0) | (o.negative ? 1u << 16 : 0);
        for (uint32_t i = 0; i < 4; ++i) bits |= o.swizzle[i] << (14 - 2 * i);
        if (n == 0) { put(s[1], 0, 8, bits >> 9); put(s[2], 23, 9, bits); }
        if (n == 1) put(s[2], 6, 17, bits);
        if (n == 2) { put(s[2], 0, 6, bits >> 11); put(s[3], 21, 11, bits); }
        put(s[0], 21 + n, 1, o.absolute);
        if (type == 2) { put(s[1], 8, 4, o.index); put(s[0], 27, 1, o.indexed); }
        if (type == 3) { put(s[1], 12, 10, o.index); put(s[3], 1, 1, o.indexed); }
        if (o.indexed) { put(s[0], 24, 1, o.address); put(s[0], 0, 2, o.address_part); }
    }

    std::vector<Slot> slots_;
    std::map<std::string, uint32_t> labels_;
    std::map<size_t, std::string> jumps_;
};

class FragmentProgram {
public:
    using Slot = std::array<uint32_t, 4>;

    FragmentProgram& op(uint32_t what, const Operand& to, const Operand& a = {}, const Operand& b = {}, const Operand& third = {}) {
        begin(what);
        Slot& s = slots_[at_];
        if (to.what == Operand::Nothing) s[0] |= 1u << 30 | 0x3Fu << 1;
        else s[0] |= to.index << 1 | (to.what == Operand::HalfTemp ? 1u << 7 : 0);
        s[0] |= to.mask << 9;
        const Operand* sources[3] = {&a, &b, &third};
        for (uint32_t i = 0; i < 3; ++i) if (sources[i]->what != Operand::Nothing) source(i, *sources[i]);
        for (const Operand* o : sources) {
            if (o->what != Operand::Constant) continue;
            const Slot value{std::bit_cast<uint32_t>(o->value[0]), std::bit_cast<uint32_t>(o->value[1]), std::bit_cast<uint32_t>(o->value[2]), std::bit_cast<uint32_t>(o->value[3])};
            if (slots_.size() == at_ + 1) slots_.push_back(value);
            else assert(slots_.back() == value && "an instruction has one constant");
        }
        return *this;
    }
    // ---- flow
    FragmentProgram& kil() { begin(fp::KIL); slots_[at_][0] |= 1u << 30 | 0x3Fu << 1; return *this; }
    FragmentProgram& ife(const std::string& other, const std::string& after) { begin(fp::IFE); goals_.push_back({at_, 2, other}); goals_.push_back({at_, 3, after}); return *this; }
    FragmentProgram& loop(uint32_t count, uint32_t initial, int32_t step, const std::string& after) {
        begin(fp::LOOP);
        slots_[at_][2] |= count << 2 | initial << 10 | (uint32_t(step) & 0xFF) << 19;
        goals_.push_back({at_, 3, after});
        return *this;
    }
    FragmentProgram& rep(uint32_t count, const std::string& after) { begin(fp::REP); slots_[at_][2] |= count << 2; goals_.push_back({at_, 3, after}); return *this; }
    FragmentProgram& brk() { begin(fp::BRK); return *this; }
    FragmentProgram& cal(const std::string& where) { begin(fp::CAL); goals_.push_back({at_, 2, where}); return *this; }
    FragmentProgram& ret() { begin(fp::RET); return *this; }
    FragmentProgram& label(const std::string& name) { labels_[name] = uint32_t(slots_.size()); return *this; }
    // ---- about the last instruction
    FragmentProgram& when(uint32_t condition, const std::string& swizzle = "xyzw", uint32_t reg = 0) {
        Slot& s = slots_[at_];
        const auto parts = swizzle_of(swizzle);
        s[1] = (s[1] & ~(0x7FFu << 18 | 1u << 31)) | condition << 18 | reg << 31;
        for (uint32_t i = 0; i < 4; ++i) s[1] |= parts[i] << (21 + 2 * i);
        return *this;
    }
    FragmentProgram& cc(uint32_t reg = 0) { slots_[at_][0] |= 1u << 8; slots_[at_][1] |= reg << 30; return *this; }        // sets the condition register
    FragmentProgram& sat() { slots_[at_][0] |= 1u << 31; return *this; }
    FragmentProgram& bx2() { slots_[at_][0] |= 1u << 21; return *this; }
    FragmentProgram& precision(uint32_t p) { slots_[at_][0] |= p << 22; return *this; }
    FragmentProgram& scale(uint32_t s) { slots_[at_][2] |= s << 28; return *this; }
    FragmentProgram& unit(uint32_t n) { slots_[at_][0] |= n << 17; return *this; }
    FragmentProgram& flat() { slots_[at_][3] |= 1u << 31; return *this; }      // the input is not divided by the interpolated 1/w
    FragmentProgram& end() { slots_[at_][0] |= 1; return *this; }

    uint32_t size() const { return uint32_t(slots_.size()); }
    std::vector<Slot> words() const {                                          // as the instructions number their bits
        std::vector<Slot> all = slots_;
        for (const Goal& g : goals_) all[g.slot][g.word] |= labels_.at(g.label) * 4;
        return all;
    }
    std::vector<uint8_t> bytes() const {                                       // in memory: big-endian words with their halves exchanged
        std::vector<uint8_t> memory;
        for (const Slot& s : words()) for (const uint32_t w : s) memory.insert(memory.end(), {uint8_t(w >> 8), uint8_t(w), uint8_t(w >> 24), uint8_t(w >> 16)});
        return memory;
    }

private:
    struct Goal { size_t slot; uint32_t word; std::string label; };

    void begin(uint32_t what) {
        at_ = slots_.size();
        const bool flow = what & 0x40;
        slots_.push_back({(what & 63) << 24, 7u << 18 | 0xE4u << 21, flow ? 1u << 31 : 0u, flow ? 0u : 0x7FCu << 19});
        if (flow) slots_.back()[0] |= 1u << 30;
    }
    void source(uint32_t n, const Operand& o) {
        Slot& s = slots_[at_];
        const uint32_t type = o.what == Operand::Input ? 1 : o.what == Operand::Constant ? 2 : 0;
        uint32_t bits = type | (type == 0 ? o.index << 2 : 0) | (o.what == Operand::HalfTemp ? 1u << 8 : 0) | (o.negative ? 1u << 17 : 0);
        for (uint32_t i = 0; i < 4; ++i) bits |= o.swizzle[i] << (9 + 2 * i);
        s[1 + n] |= bits | (o.absolute ? (n == 0 ? 1u << 29 : 1u << 18) : 0);
        s[2] |= o.precision << (19 + 3 * n);
        if (type != 1) return;
        s[0] |= o.index << 13;
        if (o.indexed) s[3] = (s[3] & ~(0x7FFu << 19)) | o.address << 19 | 1u << 30;
    }

    std::vector<Slot> slots_;
    size_t at_ = 0;                                                            // the last instruction; its constant lies behind it
    std::map<std::string, uint32_t> labels_;
    std::vector<Goal> goals_;
};

}  // namespace rsx_asm
