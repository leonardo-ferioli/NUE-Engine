// Which words are instructions? The interpreter's switches beside the recompiler's table: a million words and halfwords for the three processors, each run once on a machine that has
// nothing but the processor. Two decoders that were written apart have to agree about every word that one of them refuses; where they do not on purpose, it is said here.
#include "a32/instr.hpp"

#include "nue_legacy/arm_interp/interp.hpp"
#include "nue_test.h"

#include <iterator>
#include <string>
#include <vector>

using namespace nue::legacy::arm;
using tool::a32::Instr;
using tool::a32::Op;

namespace {

struct Listed { uint32_t word; const char* text; };
constexpr Listed kArmWords[] = {
#include "a32/media/words.inc"
#include "a32/vfp/words.inc"
};
constexpr uint32_t kNoWords[] = {
#include "a32/media/none.inc"
#include "a32/vfp/none.inc"
};

constexpr uint32_t kAt = 0x02000100;
struct Machine {
    uint32_t word = 0, second = 0;
    int stops = 0, strange = 0;
    A32Host host = a32_default_host();
    A32Core core{host};
    static Machine& of(A32Context& c) { return *static_cast<Machine*>(c.user); }
    Machine() {
        core.c.user = this;
        host.svc = [](A32Context&, uint8_t*, uint32_t) {};
        host.poll = [](A32Context& c, uint8_t*) { a32_leave(c); };
        host.read = [](A32Context& c, uint32_t address, uint32_t) { return address == kAt ? of(c).word : address == kAt + 2 ? of(c).second : 0u; };
        host.write = [](A32Context&, uint32_t, uint32_t, uint32_t) {};
        host.coprocessor_read = [](A32Context&, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return 0u; };
        host.coprocessor_write = [](A32Context&, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {};
        host.stop = [](A32Context& c, A32Stop why, uint32_t address, uint32_t what) {
            Machine& m = of(c);
            ++m.stops;
            m.strange += (why != A32Stop::Undefined && why != A32Stop::Unimplemented) || address != kAt || what != m.word;
            a32_leave(c);
        };
    }
    // True: the word is an instruction. Every register is a multiple of 8, so no exclusive access stops because of its address, and every condition of the test holds.
    bool runs(Isa isa, bool thumb, uint32_t w, uint32_t behind = 0) {
        A32Context& c = core.c;
        word = w;
        second = behind;
        stops = 0;
        for (uint32_t n = 0; n < 15; ++n) c.r[n] = 0x02001000 + n * 0x40;
        c.n = c.z = c.c = c.v = c.q = 0;
        c.mode = kModeSystem;
        c.fpscr = 0;
        c.depth = 0;
        c.budget = 2;
        a32_interpret(c, nullptr, kAt | uint32_t(thumb), isa);
        a32_stay(c);
        return stops == 0;
    }
};

// What the recompiler reads and does not run: it writes a stop for these, as the processor has its undefined exception there.
bool is_run(const Instr& i) {
    switch (i.op) {
        case Op::Undefined: case Op::Bkpt: case Op::Cdp: case Op::Ldc: case Op::Stc: case Op::Mrrc: case Op::Mcrr: return false;
        default: return true;
    }
}
// Words that only the interpreter runs, beside those of the ARM7TDMI: a block of no registers on the ARM946E-S moves its base; and the upper half of a double register, for which the
// recompiler's table has no row (a32/emit/VFP.md, "Missing").
bool more(Isa isa, bool thumb, uint32_t w) {
    if (isa == Isa::V5TE) return thumb ? (w & 0xF0FF) == 0xC000 || (w & 0xF7FF) == 0xB400 : (w & 0x0E00FFFF) == 0x08000000 && w >> 28 != 15 && (w >> 16 & 15) != 15;
    return !thumb && (w & 0x0FE00FFF) == 0x0E200B10 && w >> 28 != 15 && (w >> 12 & 15) != 15;
}

struct Count { uint32_t words = 0, run = 0, refused = 0, more = 0, wrong = 0; };
void compare(Machine& m, Isa isa, bool thumb, uint32_t w, uint32_t behind, Count& count) {
    const Instr i = thumb ? tool::a32::decode_thumb(kAt, uint16_t(w), uint16_t(behind), isa) : tool::a32::decode_arm(kAt, w, isa);
    const bool theirs = is_run(i), ours = m.runs(isa, thumb, w, behind);
    ++count.words;
    ++(theirs ? count.run : count.refused);
    if (theirs == ours) return;
    // The ARM7TDMI does something with nearly every word, and the recorded cases (recorded/run.cpp) say what: there only the other direction is an error.
    if (ours && (isa == Isa::V4T || more(isa, thumb, w))) { ++count.more; return; }
    if (++count.wrong <= 40) std::printf("  %s %s %08x: the recompiler says %s, the interpreter %s\n", isa_name(isa), thumb ? "thumb" : "arm", w, tool::a32::format(i).c_str(), ours ? "runs it" : "stops");
}

struct Random {
    uint64_t state = 0x1234567;
    uint32_t operator()() {
        uint64_t z = state += 0x9E3779B97F4A7C15ull;
        z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ z >> 27) * 0x94D049BB133111EBull;
        return uint32_t(z >> 32);
    }
};

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Machine m;
    for (const Isa isa : {Isa::V4T, Isa::V5TE, Isa::V6K}) {
        Count thumb, arm;
        for (uint32_t h = 0; h < 0x10000; ++h)
            for (const uint32_t behind : {0x46C0u, 0xF800u, 0xE800u, 0xE801u}) if (behind == 0x46C0 || h >> 11 == 30) compare(m, isa, true, h, behind, thumb);
        // Every combination of bits 27 to 20 and 7 to 4, always and without a condition. The other fields are often 0 or 15, which is what many instructions want of some of them.
        Random random;
        for (uint32_t k = 0; k < 4096; ++k) {
            for (uint32_t n = 0; n < 60; ++n) {
                uint32_t w = (n % 4 ? 0xE0000000 : 0xF0000000) | (k & 0xFF0) << 16 | (k & 15) << 4;
                const uint32_t kinds = random(), values = random();
                uint32_t filled = 0;
                for (const uint32_t at : {0u, 8u, 12u, 16u}) {
                    const uint32_t kind = kinds >> 2 * at / 4 & 3;
                    filled |= (kind == 0 ? 0 : kind == 1 ? 15 : values >> at & 15) << at;
                }
                compare(m, isa, false, w | filled, 0, arm);
            }
        }
        for (const Listed& l : kArmWords) compare(m, isa, false, l.word >> 28 == 15 ? l.word : (l.word & 0x0FFFFFFF) | 0xE0000000, 0, arm);
        for (const uint32_t w : kNoWords) compare(m, isa, false, w >> 28 == 15 ? w : (w & 0x0FFFFFFF) | 0xE0000000, 0, arm);
        for (const Count* const c : {&thumb, &arm})
            std::printf("%s %-5s %7u words: both run %u, both stop at %u, only the interpreter runs %u, %u wrong\n", isa_name(isa), c == &thumb ? "thumb" : "arm", c->words, c->run,
                        c->refused - c->more, c->more, c->wrong);
        CHECK(thumb.run > 60000 && arm.run > 50000 && arm.refused > 50000);
        CHECK_EQ(thumb.wrong + arm.wrong, 0u);
    }
    CHECK_EQ(m.strange, 0);                                     // each stop says the place and the word
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
