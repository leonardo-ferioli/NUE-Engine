// An assembler for the console's shaders (R700 microcode), for tests: programs are written here, no game is needed. It knows the words from AMD's document and shares nothing with
// the decoder but the numbers of the instructions, so that a bit in the wrong place shows. It is a header by itself: tests of other modules include it by its path.
//
//   using namespace latte_asm;
//   Program p;                                                  // out = in * c0 + PV of the group before ...
//   p.alu({{mov(x(1), r(0, 0)), mov(y(1), r(0, 1))},            // a group: what runs together
//          {op(op2::ADD, x(1), pv(0), lit(0.5f))}});
//   p.export_pixel(0, 1);                                       // R1.xyzw
//   std::vector<uint32_t> words = p.words();                    // the last instruction gets END_OF_PROGRAM
#pragma once
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace latte_asm {

namespace op2 {
enum : uint32_t {
#define NUE_R700_OP2(number, name, operands, unit) name = number,
#include "../../../../src/legacy/wiiu/gfx/shaders/third_party/mesa/r700_alu.inc"
};
}
namespace op3 {
enum : uint32_t {
#define NUE_R700_OP3(number, name, operands, unit) name = number,
#include "../../../../src/legacy/wiiu/gfx/shaders/third_party/mesa/r700_alu.inc"
};
}

constexpr uint32_t field(uint32_t value, uint32_t at, uint32_t count) { return (value & ((1ull << count) - 1)) << at; }

// ---- operands
struct Src {
    uint32_t select = 248, channel = 0;
    bool negate = false, absolute = false, relative = false;
    uint32_t literal = 0;
    Src operator-() const { Src s = *this; s.negate = !s.negate; return s; }
};
inline Src r(uint32_t n, uint32_t channel) { return {n, channel}; }                      // register
inline Src c(uint32_t n, uint32_t channel) { return {256 + n, channel}; }                // uniform register
inline Src kc0(uint32_t n, uint32_t channel) { return {128 + n, channel}; }              // of the clause's first window
inline Src kc1(uint32_t n, uint32_t channel) { return {160 + n, channel}; }
inline Src lit(uint32_t bits) { Src s{253, 0}; s.literal = bits; return s; }
inline Src lit(float v) { return lit(std::bit_cast<uint32_t>(v)); }
inline Src lit(int32_t v) { return lit(uint32_t(v)); }
inline Src zero() { return {248, 0}; }
inline Src one() { return {249, 0}; }
inline Src one_int() { return {250, 0}; }
inline Src minus_one_int() { return {251, 0}; }
inline Src half() { return {252, 0}; }
inline Src pv(uint32_t channel) { return {254, channel}; }                               // what the group before gave
inline Src ps() { return {255, 0}; }
inline Src absolute(Src s) { s.absolute = true; return s; }
inline Src relative(Src s) { s.relative = true; return s; }                              // plus the index of the instruction

struct Dst { uint32_t target = 0, channel = 0; bool write = true, relative = false; };
inline Dst d(uint32_t n, uint32_t channel) { return {n, channel}; }
inline Dst x(uint32_t n) { return {n, 0}; }
inline Dst y(uint32_t n) { return {n, 1}; }
inline Dst z(uint32_t n) { return {n, 2}; }
inline Dst w(uint32_t n) { return {n, 3}; }
inline Dst none(uint32_t channel = 0) { return {0, channel, false}; }                    // the result goes to PV or PS only
inline Dst relative(Dst t) { t.relative = true; return t; }

// ---- arithmetic
struct Alu {
    uint32_t number = 0; bool three = false;
    Dst to; Src a, b, c;
    uint32_t output = 0, index_mode = 0, predicate = 0; bool clamped = false, update_execute = false, update_predicate = false;
    Alu clamp() const { Alu i = *this; i.clamped = true; return i; }
    Alu times2() const { Alu i = *this; i.output = 1; return i; }
    Alu times4() const { Alu i = *this; i.output = 2; return i; }
    Alu halved() const { Alu i = *this; i.output = 3; return i; }
    Alu execute() const { Alu i = *this; i.update_execute = true; return i; }            // the test decides which pixels go on after the clause
    Alu predicates() const { Alu i = *this; i.update_predicate = true; return i; }       // and which instructions run from the next group on
    Alu when(bool one) const { Alu i = *this; i.predicate = one ? 3 : 2; return i; }
    Alu indexed(uint32_t mode) const { Alu i = *this; i.index_mode = mode; return i; }   // 0 to 3 AR.x to AR.w, 4 the loop index
};
inline Alu op(uint32_t number, Dst to, Src a, Src b = {}) { Alu i; i.number = number; i.to = to; i.a = a; i.b = b; return i; }
inline Alu op3i(uint32_t number, Dst to, Src a, Src b, Src c) { Alu i = op(number, to, a, b); i.three = true; i.c = c; return i; }
inline Alu mov(Dst to, Src a) { return op(op2::MOV, to, a); }
// The four instructions of a reduction: DOT4, CUBE, MAX4. `written`: the channels that keep the result.
inline std::vector<Alu> reduction(uint32_t number, uint32_t target, uint32_t written, std::array<Src, 4> a, std::array<Src, 4> b) {
    std::vector<Alu> g;
    for (uint32_t n = 0; n < 4; ++n) g.push_back(op(number, Dst{target, n, (written >> n & 1) != 0}, a[n], b[n]));
    return g;
}
inline std::vector<Alu> cube(uint32_t target, uint32_t source) {                         // of R[source].xyz
    return reduction(op2::CUBE, target, 15, {r(source, 2), r(source, 2), r(source, 0), r(source, 1)}, {r(source, 1), r(source, 0), r(source, 2), r(source, 2)});
}
using Group = std::vector<Alu>;

enum Clause : uint32_t { ALU = 8, PUSH_BEFORE = 9, POP_AFTER = 10, POP2_AFTER = 11, CONTINUE_CLAUSE = 13, BREAK_CLAUSE = 14, ELSE_AFTER = 15 };
struct Window { uint32_t bank = 0, line = 0, mode = 0; };                                // mode: 1 16 registers, 2 32, 3 32 counted from the loop index

// ---- fetches
struct Tex {
    uint32_t op = 16, resource = 0, sampler = 0, target = 0, source = 0;
    std::array<uint32_t, 4> select{0, 1, 2, 3}, from{0, 1, 2, 3};
    int32_t bias = 0;                                                                    // sixteenths
    uint32_t normalized = 15;
    std::array<int32_t, 3> offset{};                                                     // half texels
    bool source_relative = false, target_relative = false;
};
struct Vtx {
    uint32_t op = 0 /* 1: by semantic */, type = 0, buffer = 0, source = 0, source_channel = 0, target = 0, format = 35 /* 32_32_32_32_FLOAT */, number = 0, offset = 0, endian = 0;
    std::array<uint32_t, 4> select{0, 1, 2, 3};
    bool is_signed = false, no_zero = false, format_of_buffer = false;
    uint32_t bytes = 16;
};

struct Mem {                                                                             // a read of the scratch buffer
    uint32_t op = 0, base = 0, target = 0, burst = 1, index = 127 /* none */, index_channel = 0, format = 35, number = 0, element = 4, array_size = 1;
    std::array<uint32_t, 4> select{0, 1, 2, 3};
};

enum Flow : uint32_t {
    NOP = 0, TEX = 1, VTX = 2, VTX_TC = 3, LOOP_START = 4, LOOP_END = 5, LOOP_START_DX10 = 6, LOOP_START_NO_AL = 7, LOOP_CONTINUE = 8, LOOP_BREAK = 9, JUMP = 10, PUSH = 11, PUSH_ELSE = 12,
    ELSE = 13, POP = 14, POP_JUMP = 15, POP_PUSH = 16, POP_PUSH_ELSE = 17, CALL = 18, CALL_FS = 19, RETURN = 20, EMIT_VERTEX = 21, EMIT_CUT_VERTEX = 22, CUT_VERTEX = 23, KILL = 24,
};
enum Condition : uint32_t { ACTIVE = 0, NEVER = 1, WHEN = 2, UNLESS = 3 };               // the last two with a boolean constant
enum Memory : uint32_t { STREAM0 = 0x20, STREAM1 = 0x21, STREAM2 = 0x22, STREAM3 = 0x23, SCRATCH = 0x24, RING = 0x26, EXPORT = 0x27, EXPORT_DONE = 0x28 };

class Program {
public:
    uint32_t here() const { return uint32_t(cf_.size()); }                               // the number of the next control flow instruction: what jumps name
    // ---- clauses
    Program& alu(std::vector<Group> groups, uint32_t clause = ALU, Window first = {}, Window second = {}) {
        std::vector<uint32_t> code;
        for (const Group& g : groups) put(g, code);
        const uint32_t slots = uint32_t(code.size() / 2);
        cf_.push_back({field(first.bank, 22, 4) | field(second.bank, 26, 4) | field(first.mode, 30, 2),
                       field(second.mode, 0, 2) | field(first.line, 2, 8) | field(second.line, 10, 8) | field(slots - 1, 18, 7) | field(clause, 26, 4) | 1u << 31, std::move(code), false, true});
        return *this;
    }
    Program& tex(std::vector<Tex> list) {
        std::vector<uint32_t> code;
        for (const Tex& t : list) {
            code.push_back(field(t.op, 0, 5) | field(t.resource, 8, 8) | field(t.source, 16, 7) | field(t.source_relative, 23, 1));
            code.push_back(field(t.target, 0, 7) | field(t.target_relative, 7, 1) | four(t.select, 9) | field(uint32_t(t.bias), 21, 7) | field(t.normalized, 28, 4));
            code.push_back(field(uint32_t(t.offset[0]), 0, 5) | field(uint32_t(t.offset[1]), 5, 5) | field(uint32_t(t.offset[2]), 10, 5) | field(t.sampler, 15, 5) | four(t.from, 20));
            code.push_back(0);
        }
        return fetch(TEX, uint32_t(list.size()), std::move(code));
    }
    Program& vtx(std::vector<Vtx> list, uint32_t flow = VTX) {
        std::vector<uint32_t> code;
        for (const Vtx& v : list) {
            code.push_back(field(v.op, 0, 5) | field(v.type, 5, 2) | field(v.buffer, 8, 8) | field(v.source, 16, 7) | field(v.source_channel, 24, 2) | field(v.bytes - 1, 26, 6));
            code.push_back(field(v.target, 0, 8) | four(v.select, 9) | field(v.format_of_buffer, 21, 1) | field(v.format, 22, 6) | field(v.number, 28, 2) | field(v.is_signed, 30, 1) |
                           field(v.no_zero, 31, 1));
            code.push_back(field(v.offset, 0, 16) | field(v.endian, 16, 2) | 1u << 19);
            code.push_back(0);
        }
        return fetch(flow, uint32_t(list.size()), std::move(code));
    }
    Program& mem(std::vector<Mem> list, uint32_t flow = VTX) {
        std::vector<uint32_t> code;
        for (const Mem& r : list) {
            const bool indexed = r.index != 127;
            code.push_back(2u | field(r.element - 1, 5, 2) | field(r.op, 8, 3) | field(indexed, 12, 1) | field(indexed ? r.index : 0, 16, 7) | field(r.index_channel, 24, 2) | field(r.burst - 1, 26, 4));
            code.push_back(field(r.target, 0, 7) | four(r.select, 9) | field(r.format, 22, 6) | field(r.number, 28, 2));
            code.push_back(field(r.base, 0, 13) | 1u << 19 | field(r.array_size - 1, 20, 12));
            code.push_back(0);
        }
        return fetch(flow, uint32_t(list.size()), std::move(code));
    }
    // ---- flow
    Program& flow(uint32_t op, uint32_t address = 0, uint32_t pop = 0, uint32_t condition = ACTIVE, uint32_t constant = 0) {
        cf_.push_back({address, field(pop, 0, 3) | field(constant, 3, 5) | field(condition, 8, 2) | field(op, 23, 7) | 1u << 31, {}, false, false});
        return *this;
    }
    Program& target(uint32_t of, uint32_t address) { cf_[of].w0 = address; return *this; }                      // fills in a jump forward
    Program& end() { cf_.back().w1 |= 1u << 21; return *this; }                                                 // here, when subroutines follow
    // ---- exports
    Program& exports(uint32_t op, uint32_t type, uint32_t base, uint32_t source, uint32_t burst = 1, std::array<uint32_t, 4> select = {0, 1, 2, 3}) {
        cf_.push_back({field(base, 0, 13) | field(type, 13, 2) | field(source, 15, 7), four(select, 0) | field(burst - 1, 17, 4) | field(op, 23, 7) | 1u << 31, {}, false, false});
        return *this;
    }
    Program& export_pixel(uint32_t target, uint32_t source, std::array<uint32_t, 4> select = {0, 1, 2, 3}) { return exports(EXPORT_DONE, 0, target, source, 1, select); }
    Program& export_position(uint32_t source, uint32_t base = 60, uint32_t burst = 1) { return exports(EXPORT_DONE, 1, base, source, burst); }
    Program& export_parameter(uint32_t number, uint32_t source, uint32_t burst = 1) { return exports(EXPORT_DONE, 2, number, source, burst); }
    // Memory: words (`element` of them a register, 4 usual) at `base`, plus those that `index`.x says when it is a register (127: none). `array_size`: elements - 1, as it is in the word.
    Program& memory(uint32_t op, uint32_t base, uint32_t source, uint32_t mask = 15, uint32_t burst = 1, uint32_t index = 127, uint32_t element = 4, uint32_t array_size = 0xFFF) {
        cf_.push_back({field(base, 0, 13) | field(index != 127 ? 1 : 0, 13, 2) | field(source, 15, 7) | field(index != 127 ? index : 0, 23, 7) | field(element - 1, 30, 2),
                       field(array_size, 0, 12) | field(mask, 12, 4) | field(burst - 1, 17, 4) | field(op, 23, 7) | 1u << 31, {}, false, false});
        return *this;
    }

    // Control flow first, then the clauses, those that fetch at a multiple of 16 bytes.
    std::vector<uint32_t> words(bool ends = true) const {
        std::vector<Instruction> cf = cf_;
        if (ends) {
            bool ended = false;
            for (const Instruction& i : cf) ended = ended || (!i.alu && (i.w1 >> 21 & 1));
            if (!ended) {
                if (cf.empty() || cf.back().alu) cf.push_back({0, 1u << 31, {}, false, false});     // a clause of arithmetic cannot be the last: it has no such bit
                cf.back().w1 |= 1u << 21;
            }
        }
        std::vector<uint32_t> out(cf.size() * 2);
        for (size_t n = 0; n < cf.size(); ++n) {
            Instruction& i = cf[n];
            if (!i.clause.empty()) {
                while (i.fetch && out.size() % 4) out.push_back(0);
                i.w0 |= uint32_t(out.size() / 2);
                out.insert(out.end(), i.clause.begin(), i.clause.end());
            }
            out[n * 2] = i.w0;
            out[n * 2 + 1] = i.w1;
        }
        return out;
    }

private:
    struct Instruction { uint32_t w0 = 0, w1 = 0; std::vector<uint32_t> clause; bool fetch = false, alu = false; };
    static uint32_t four(const std::array<uint32_t, 4>& s, uint32_t at) { return field(s[0], at, 3) | field(s[1], at + 3, 3) | field(s[2], at + 6, 3) | field(s[3], at + 9, 3); }
    Program& fetch(uint32_t op, uint32_t count, std::vector<uint32_t> code) {
        cf_.push_back({0, field((count - 1) & 7, 10, 3) | field((count - 1) >> 3, 19, 1) | field(op, 23, 7) | 1u << 31, std::move(code), true, false});
        return *this;
    }
    static void put(const Group& g, std::vector<uint32_t>& code) {
        std::vector<uint32_t> literals;                                                  // equal ones share a place; there is room for four
        const auto channel = [&](const Src& s) -> uint32_t {
            if (s.select != 253) return s.channel;
            for (size_t n = 0; n < literals.size(); ++n) if (literals[n] == s.literal) return uint32_t(n);
            literals.push_back(s.literal);
            return uint32_t(literals.size() - 1);
        };
        for (size_t n = 0; n < g.size(); ++n) {
            const Alu& i = g[n];
            const uint32_t ca = channel(i.a), cb = channel(i.b);
            code.push_back(field(i.a.select, 0, 9) | field(i.a.relative, 9, 1) | field(ca, 10, 2) | field(i.a.negate, 12, 1) | field(i.b.select, 13, 9) | field(i.b.relative, 22, 1) |
                           field(cb, 23, 2) | field(i.b.negate, 25, 1) | field(i.index_mode, 26, 3) | field(i.predicate, 29, 2) | field(n + 1 == g.size(), 31, 1));
            const uint32_t common = field(i.to.target, 21, 7) | field(i.to.relative, 28, 1) | field(i.to.channel, 29, 2) | field(i.clamped, 31, 1);
            if (i.three) code.push_back(common | field(i.c.select, 0, 9) | field(i.c.relative, 9, 1) | field(channel(i.c), 10, 2) | field(i.c.negate, 12, 1) | field(i.number, 13, 5));
            else code.push_back(common | field(i.a.absolute, 0, 1) | field(i.b.absolute, 1, 1) | field(i.update_execute, 2, 1) | field(i.update_predicate, 3, 1) | field(i.to.write, 4, 1) |
                                field(i.output, 5, 2) | field(i.number, 7, 11));
        }
        if (literals.size() % 2) literals.push_back(0);
        code.insert(code.end(), literals.begin(), literals.end());
    }
    std::vector<Instruction> cf_;
};

}  // namespace latte_asm
