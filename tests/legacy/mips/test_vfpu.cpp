// The PSP's vector unit through the whole path: assembled (make_vfpu.cpp), translated, compiled, run. Every instruction that calculates, in every size, against a second description of the unit (vfpu_reference.hpp): with
// prefixes that only the running program knows, with prefixes that the recompiler folds into the instruction, and with rows for columns and a result over its operand.
#include "vfpu.h"

#include "mips/pipeline_machine.hpp"
#include "nue_test.h"
#include "vfpu_forms.hpp"
#include "vfpu_reference.hpp"

#include <iterator>

using namespace nue::legacy::mips::test;
using namespace vfpu_guest;

struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi32; };
using Machine = PipelineMachine<PspEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_vfpu "/vfpu.nmp";
static constexpr uint32_t kBlock = Machine::kData;

namespace {

class Random {
public:
    uint32_t next() { state_ ^= state_ << 13; state_ ^= state_ >> 7; state_ ^= state_ << 17; return uint32_t(state_ >> 16); }
    uint32_t below(uint32_t n) { return next() % n; }
    // What the unit has rules for, numbers of every size, numbers near each other, whole numbers, any bits
    uint32_t operand() {
        static constexpr uint32_t edges[] = {0, 0x80000000, 0x3F800000, 0xBF800000, 0x40000000, 0x3F000000, 0x7F800000, 0xFF800000, 0x7F800001, 0xFFC12345, 0x7FFFFFFF, 0x00000001, 0x807FFFFF, 0x00800000,
                                             0x80800000, 0x7F7FFFFF, 0xFF7FFFFF, 0x00FFFFFF, 0x4F000000, 0xCF000000, 0x3F7FFFFF, 0x3FC00000, 0x40600000, 0x3EAAAAAB};
        switch (below(8)) {
        case 0: return edges[below(uint32_t(std::size(edges)))];
        case 1: return next() ^ next() << 16;
        case 2: return raw(float(int32_t(next()) % 2000) / 4);
        case 3: return (next() & 0x80000000) | (0x3F800000 + (next() % 7 << 20));
        case 4: return (next() & 0x80000000) | (125 + below(6)) << 23 | ((next() ^ next() << 12) & 0x7FFFFF);
        case 5: return (next() & 0x80000000) | (1 + below(254)) << 23 | ((next() ^ next() << 12) & 0x7FFFFF);
        case 6: return below(4) ? below(65536) : 0u - below(65536);
        default: return raw(float(below(4000)) / 1000 - 2);
        }
    }
    uint32_t source_prefix() { return below(3) == 0 ? 0xE4 : below(3) == 0 ? (0xE4 | next() << 16) & 0xF00E4 : (next() ^ next() << 11) & 0xFFFFF; }
    uint32_t destination_prefix() { return below(2) == 0 ? 0 : (next() ^ next() << 9) & 0xFFF; }

private:
    static uint32_t raw(float v) { return vfpu_reference::raw(v); }
    uint64_t state_ = 0x9E3779B97F4A7C15ull;
};

struct Block {
    uint32_t matrices[3][16];                                    // D, S, T: v[0] to v[47]
    uint32_t s, t, d, conditions;
};

unsigned wrong = 0, looked = 0;

// What one run left against what the reference says for the same registers and prefixes
void compare(Machine& m, const Form& f, unsigned run, const Block& block, const Prefixes& p, unsigned vd, unsigned vs, unsigned vt) {
    vfpu_reference::Unit unit;
    std::memcpy(unit.v, block.matrices, sizeof block.matrices);
    unit.conditions = block.conditions;
    unit.s = p.s;
    unit.t = p.t;
    unit.d = p.d;
    unit.run(f.op, f.n, f.extra, vd, vs, vt);
    const uint32_t from = kBlock + kResults + run * kResultSize, matrix = vd / 4 % 8 * 16;
    bool same = m.read<uint32_t>(from + kAfterConditions) == unit.conditions;
    for (unsigned k = 0; k < 16; ++k) same = same && m.read<uint32_t>(from + 4 * k) == unit.v[matrix + k];
    const uint32_t nothing[3] = {0xE4, 0xE4, 0};
    for (unsigned k = 0; k < 3; ++k) same = same && m.read<uint32_t>(from + kAfterPrefixes + 4 * k) == nothing[k];
    ++looked;
    if (same) return;
    if (++wrong > 40) return;
    std::printf("  %s, run %u, prefixes %05x %05x %03x, conditions %02x -> %02x instead of %02x\n", f.function().c_str(), run, unsigned(p.s), unsigned(p.t), unsigned(p.d), unsigned(block.conditions),
                unsigned(m.read<uint32_t>(from + kAfterConditions)), unsigned(unit.conditions));
    for (unsigned row = 0; row < 4; ++row) {
        std::printf("    ");
        for (unsigned which = 0; which < 3; ++which) { for (unsigned column = 0; column < 4; ++column) std::printf(" %08x", unsigned(block.matrices[which][4 * column + row])); std::printf(which < 2 ? " |" : " ->"); }
        for (unsigned column = 0; column < 4; ++column) std::printf(" %08x", unsigned(m.read<uint32_t>(from + 4 * (4 * column + row))));
        std::printf(" not");
        for (unsigned column = 0; column < 4; ++column) std::printf(" %08x", unsigned(unit.v[matrix + 4 * column + row]));
        std::printf("\n");
    }
}

void run(Machine& m, const Form& f, Random& random, unsigned times) {
    const uint32_t function = m[f.function().c_str()];
    for (unsigned k = 0; k < times; ++k) {
        Block b;
        for (auto& matrix : b.matrices) for (uint32_t& v : matrix) v = random.operand();
        if (k == 0) for (auto& matrix : b.matrices) for (uint32_t& v : matrix) v = vfpu_reference::raw(float(int(random.below(9)) - 4));       // small whole numbers: any order of adding gives the same
        b.s = k < 2 ? 0xE4 : random.source_prefix();
        b.t = k < 2 ? 0xE4 : random.source_prefix();
        b.d = k < 2 ? 0 : random.destination_prefix();
        b.conditions = random.below(64);
        for (unsigned which = 0; which < 3; ++which) for (unsigned i = 0; i < 16; ++i) m.write<uint32_t>(kBlock + 64 * which + 4 * i, b.matrices[which][i]);
        m.write<uint32_t>(kBlock + kPrefixes, b.s);
        m.write<uint32_t>(kBlock + kPrefixes + 4, b.t);
        m.write<uint32_t>(kBlock + kPrefixes + 8, b.d);
        m.write<uint32_t>(kBlock + kConditions, b.conditions);
        m.call_at(function, kBlock);
        compare(m, f, 0, b, {b.s, b.t, b.d}, 0, 4, 8);
        if (!f.first) continue;
        for (unsigned folded = 0; folded < 3; ++folded) compare(m, f, folded + 1, b, kFolded[folded], 0, 4, 8);
        compare(m, f, 4, b, {0xE4, 0xE4, 0}, 0x24, 0x24, 0x28);
    }
}

}  // namespace

TEST_CASE(every_instruction) {
    Machine m(kGuest, vfpu_module);
    nue::legacy::mips::ops::vfpu::reset_control(m.ctx);
    Random random;
    std::string last;
    unsigned before = 0;
    for (const Form& f : forms()) {
        if (f.op != last && wrong != before) std::printf("  %s: %u wrong\n", last.c_str(), wrong - before);
        if (f.op != last) before = wrong;
        last = f.op;
        run(m, f, random, f.first ? 160 : 60);
    }
    CHECK_EQ(wrong, 0u);
    CHECK(looked > 100000);
    // Nobody wrote into the other matrices: all of them but the one that the guest uses to use up prefixes are as the machine made them
    for (unsigned k = 48; k < 112; ++k) CHECK_EQ(vfpu_reference::raw(m.ctx.v[k]), 0u);
}

// The same instructions while coprocessor 1 rounds another way: the vector unit does not follow. The guest has no ctc1 in these functions, so only what works in whole numbers can be asked for here
TEST_CASE(whole_number_operations_in_every_mode) {
    Machine m(kGuest, vfpu_module);
    nue::legacy::mips::ops::vfpu::reset_control(m.ctx);
    Random random;
    wrong = looked = 0;
    for (uint32_t mode = 1; mode < 4; ++mode) {
        m.ctx.fcr31 = mode;
        for (const Form& f : forms()) {
            if (!f.first) continue;
            bool whole = false;
            for (const char* const name : {"vdot", "vhdp", "vdet", "vfad", "vavg", "vcrsp", "vqmul", "vmmul", "vtfm", "vhtfm", "vsin", "vcos", "vasin", "vlog2", "vrcp", "vsqrt", "vf2in", "vf2iz", "vmin", "vscmp"}) whole = whole || f.op == name;
            if (whole) run(m, f, random, 20);
        }
    }
    CHECK_EQ(wrong, 0u);
    CHECK(looked > 10000);
}

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(whole_number_operations_in_every_mode);
TEST_MAIN_END
