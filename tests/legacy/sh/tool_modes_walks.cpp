// The analysis of FPSCR's modes against programs that run. Programs are put together by chance from what changes FPSCR and from what keeps it: toggles, constants, bits computed in registers, pushes and pops, calls to
// functions further on, calls through a table, loops, branches, tail calls, delay slots. A small processor of the test's own runs each of them many times with other branches taken, from every mode, and at every
// instruction that depends on a mode it asks: if the analysis says something, is it so? The analysis may say "not known" whenever it likes; how much it does know is counted, so that it cannot pass by knowing nothing.
// Every other program begins by writing FPSCR and never loads it from memory that nobody knows, as compiled ones do: of those it has to know more.
#include "analyse/modes.hpp"
#include "analyse_support.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;
using recomp::FpuModes;
using recomp::Mode;

namespace {

struct Chance {
    uint32_t state;
    uint32_t next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    uint32_t below(uint32_t n) { return (next() >> 7) % n; }
};

constexpr uint32_t kBase = 0x8C010000u, kEnd = 0xFFFFFFF0u;

// ---------------------------------------------------------------------------------------------------- the programs
struct Writer {
    Assembler a{kBase, Profile::sh4};
    Chance chance;
    std::vector<Assembler::Label> functions;
    Assembler::Label table;
    const bool ordinary;
    size_t self = 0;
    unsigned depth = 0;

    Writer(uint32_t seed, bool ordinary) : chance{seed}, ordinary(ordinary) {}

    void depends() { if (chance.below(2)) a.op(Op::fadd, 1, 2); else a.op(Op::fmov_reg, 2, 4); }
    // Something that does no harm in a delay slot, and sometimes changes the mode there.
    void slot() {
        switch (chance.below(4)) {
            case 0: a.op(Op::fschg); break;
            case 1: depends(); break;
            default: a.nop(); break;
        }
    }
    void call(size_t which) {
        a.push_pr();
        if (chance.below(2)) { a.bsr(functions[which]); slot(); }
        else { a.literal(functions[which], r2); a.jsr(r2); slot(); }
        a.pop_pr();
    }
    void piece() {
        depends();
        switch (chance.below(depth < 3 ? 14 : 9)) {
            case 0: a.op(Op::fschg); break;
            case 1: a.literal(0x00040001u | chance.below(4) << 19, r1); a.op(Op::lds_fpscr, 0, r1); break;
            case 2: a.op(Op::sts_fpscr, r1); a.mov(8, r2); a.op(Op::shll16, r2); a.op(Op::xor_, r1, r2); a.op(Op::lds_fpscr, 0, r1); break;                // the other PR
            case 3: a.op(Op::sts_fpscr, r3); a.literal(chance.below(2) ? ~kFpscrPr : ~kFpscrSz, r2); a.op(Op::and_, r2, r3); a.op(Op::lds_fpscr, 0, r2); break;
            case 4: a.op(Op::sts_fpscr, r3); a.literal(chance.below(2) ? kFpscrPr : kFpscrSz, r2); a.op(Op::or_, r3, r2); a.op(Op::lds_fpscr, 0, r3); break;
            case 5: if (self + 1 < functions.size()) call(self + 1 + chance.below(uint32_t(functions.size() - self) - 1)); break;
            case 6:                                              // whoever is in the table: always somebody further on
                if (self >= 4) break;
                a.push_pr(); a.literal(table, r2); a.load_disp(4 * chance.below(4), r2, r2); a.jsr(r2); slot(); a.pop_pr();
                break;
            case 7: if (ordinary) a.nop(); else a.op(Op::lds_l_fpscr, 0, r8); break;                                       // from memory that nobody knows
            case 8: a.op(Op::frchg); break;
            case 9: {                                            // kept on the stack while something else happens
                ++depth;
                a.op(Op::sts_l_fpscr, r15); piece(); a.op(Op::lds_l_fpscr, 0, r15);
                --depth;
                break;
            }
            case 10: {                                           // so is a floating point register: 4 or 8 bytes, and the same mode at both ends
                ++depth;
                a.op(Op::fmov_store_dec, r15, 12); a.op(Op::sts_l_fpscr, r15); piece(); a.op(Op::lds_l_fpscr, 0, r15); a.op(Op::fmov_load_inc, 12, r15);
                --depth;
                break;
            }
            case 11: {                                           // around something, or not
                ++depth;
                const auto other = a.label();
                a.tst(1u);
                if (chance.below(2)) { a.bt_s(other); slot(); } else a.bf(other);
                piece();
                if (chance.below(2)) {
                    const auto end = a.label();
                    a.bra(end); slot();
                    a.bind(other); piece();
                    a.bind(end);
                } else a.bind(other);
                --depth;
                break;
            }
            case 12: {                                           // twice or three times
                ++depth;
                const auto loop = a.bound();
                piece();
                a.tst(2u);
                if (chance.below(2)) { a.bf_s(loop); slot(); } else a.bf(loop);
                --depth;
                break;
            }
            default: a.push(r14); a.op(Op::sts_fpscr, r14); piece(); a.op(Op::lds_fpscr, 0, r14); a.pop(r14); break;                                        // in a register that calls keep
        }
        depends();
    }
    Program write(std::vector<uint32_t>* starts) {
        const size_t count = 6 + chance.below(5);
        for (size_t f = 0; f < count; ++f) functions.push_back(a.label());
        table = a.label();
        for (self = 0; self < count; ++self) {
            a.bind(functions[self]);
            starts->push_back(a.function("f" + std::to_string(self)));
            if (ordinary && self == 0) { a.literal(0x00040001u, r1); a.op(Op::lds_fpscr, 0, r1); }
            for (unsigned n = 1 + chance.below(5); n > 0; --n) { piece(); if (self + 1 == count) break; }
            if (self + 1 < count && chance.below(4) == 0) { a.literal(functions[self + 1], r1); a.jmp(r1); slot(); }                                       // the last call is a jump
            else { a.rts(); slot(); }
            a.pool();
        }
        a.align(4);
        a.bind(table);
        for (unsigned k = 0; k < 4; ++k) a.address(functions[count - 1 - chance.below(uint32_t(count) - 4)]);
        return a.program("walks");
    }
};

// ---------------------------------------------------------------------------------------------------- the processor
struct Machine {
    const Looked& looked;
    Chance chance;
    uint32_t r[16] = {}, pr = kEnd, fpscr = 0, pc = 0;
    bool t = false;
    std::map<uint32_t, uint32_t> memory;
    unsigned asked = 0, told = 0, wrong = 0, steps = 0;

    Machine(const Looked& l, uint32_t seed) : looked(l), chance{seed} {}

    uint32_t load(uint32_t address) {
        uint32_t v = 0;
        if (looked.program.read_word(0, address, &v)) return v;
        const auto at = memory.find(address);
        return at != memory.end() ? at->second : memory[address] = 0x00040000u | chance.below(4) << 19;                  // what nobody wrote: any mode
    }
    void depends(const isa::Instruction& i) {
        if (!i.is(isa::kByPr | isa::kBySz)) return;
        const bool now[2] = {(fpscr & kFpscrPr) != 0, (fpscr & kFpscrSz) != 0};
        asked += 2;
        for (const GuestFunction& f : looked.analysis.functions) {         // no instruction of these programs is in two
            const auto at = f.modes.find(i.address);
            if (at == f.modes.end()) continue;
            const Mode said[2] = {at->second.pr, at->second.sz};
            for (int k = 0; k < 2; ++k) {
                if (said[k] == Mode::unknown) continue;
                ++told;
                if ((said[k] == Mode::set) != now[k] && ++wrong == 1) std::printf("    at %08X %s is %d, and the analysis says %d\n", unsigned(i.address), k ? "SZ" : "PR", int(now[k]), int(!now[k]));
            }
            return;
        }
    }
    isa::Instruction at(uint32_t address) {
        uint16_t word = 0;
        if (!looked.program.read_half(0, address, &word)) { std::printf("    ran out of the program at %08X\n", unsigned(address)); ++wrong; return {}; }
        return isa::decode(address, word, Profile::sh4);
    }
    void plain(const isa::Instruction& i) {
        depends(i);
        uint32_t &n = r[i.n & 15], &m = r[i.m & 15];
        const uint32_t wide = fpscr & kFpscrSz ? 8 : 4;
        switch (i.op) {
            case Op::nop: case Op::fadd: case Op::fmov_reg: case Op::frchg: break;
            case Op::fschg: fpscr ^= kFpscrSz; break;
            case Op::lds_fpscr: fpscr = m; break;
            case Op::sts_fpscr: n = fpscr; break;
            case Op::lds_l_fpscr: fpscr = load(m); m += 4; break;
            case Op::sts_l_fpscr: n -= 4; memory[n] = fpscr; break;
            case Op::lds_l_pr: pr = load(m); m += 4; break;
            case Op::sts_l_pr: n -= 4; memory[n] = pr; break;
            case Op::mov_l_store_dec: { const uint32_t v = m; n -= 4; memory[n] = v; break; }
            case Op::mov_l_load_inc: { const uint32_t v = load(m); m += 4; n = v; break; }
            case Op::fmov_store_dec: n -= wide; memory[n] = chance.next(); if (wide == 8) memory[n + 4] = chance.next(); break;
            case Op::fmov_load_inc: m += wide; break;
            case Op::mov_l_pc: n = load(i.target()); break;
            case Op::mov_l_load_disp: n = load(m + i.displacement()); break;
            case Op::mov_imm: n = uint32_t(i.simm()); break;
            case Op::shll16: n <<= 16; break;
            case Op::and_: n &= m; break;
            case Op::or_: n |= m; break;
            case Op::xor_: n ^= m; break;
            case Op::tst_imm: t = chance.below(2) != 0; break;     // the programs only ask to go one way or the other
            default: std::printf("    the test's processor does not have %s\n", i.text().c_str()); ++wrong; break;
        }
    }
    // One function, from outside, until it returns.
    void run(uint32_t function, uint32_t mode) {
        fpscr = mode;
        pr = kEnd;
        pc = function;
        r[15] = 0x8CF00000u;
        r[8] = 0x8C800000u;
        for (steps = 0; pc != kEnd && steps < 4000 && !wrong; ++steps) {
            const isa::Instruction i = at(pc);
            if (!i.is(isa::kBranch)) { plain(i); pc += 2; continue; }
            const bool taken = !i.is(isa::kConditional) || t == (i.op == Op::bt || i.op == Op::bt_s);
            const uint32_t next = pc + (i.is(isa::kDelayed) ? 4 : 2), to = i.is(isa::kReturn) ? pr : i.is(isa::kIndirect) ? r[i.m] : i.target();
            if (i.is(isa::kCall)) pr = next;
            if (i.is(isa::kDelayed)) plain(at(pc + 2));
            pc = taken ? to : next;
        }
    }
};

}  // namespace

TEST_CASE(programs_by_chance) {
    unsigned long long asked[2] = {}, told[2] = {};              // [1]: the ordinary ones
    unsigned wrong = 0;
    for (uint32_t seed = 1; seed <= 300 && wrong < 5; ++seed) {
        const bool ordinary = (seed & 1) != 0;
        Writer w(seed * 0x9E3779B1u, ordinary);
        std::vector<uint32_t> starts;
        Looked l = look(w.write(&starts));
        CHECK_CLEAN(l);
        recomp::follow_modes(l.program, l.config, l.analysis);
        Machine m(l, seed ^ 0x5A5A5A5Au);
        for (unsigned turn = 0; turn < 12 && !m.wrong; ++turn) m.run(starts[0], 0x00040001u | (turn & 3) << 19);
        CHECK_EQ(m.wrong, 0u);
        if (m.wrong) { std::printf("    the program of seed %u\n", unsigned(seed)); ++wrong; }
        asked[ordinary] += m.asked;
        told[ordinary] += m.told;
    }
    std::printf("  of %llu questions %llu answered, of %llu in ordinary programs %llu\n", asked[0], told[0], asked[1], told[1]);
    CHECK(asked[0] > 50000 && asked[1] > 50000);
    CHECK(told[0] * 6 > asked[0]);
    CHECK(told[1] * 3 > asked[1]);                               // these too change the mode more often than any compiler does
}

TEST_MAIN_BEGIN
RUN(programs_by_chance);
TEST_MAIN_END
