// Runs of x87 instructions as compilers write them: values that come from memory, meet on the stack in any order, and go back. In most runs the stack is deep enough; in
// some it overflows or runs out, and the processor's answer to that is compared as well.
//
// What the model does not hold is kept out by how the programs are made: the constants with 64 bits and 64-bit integers do not go into arithmetic, and no run multiplies
// so often that a result leaves the range of a double (x87.h).
#include "forms.hpp"
#include "input.hpp"

namespace insn {
namespace {

class Run {
public:
    explicit Run(uint64_t seed) : r_{seed} {}
    Bytes code;
    bool compares = false;                                              // a status word went to ax, or a comparison into the flags

    void step() {
        switch (r_.below(20)) {
        case 0: case 1: case 2: case 3: return load();
        case 4: case 5: case 6: return with_registers();
        case 7: case 8: return with_memory();
        case 9: case 10: put({0xD9, uint8_t(0xC8 | place())}); return;   // fxch
        case 11: { static constexpr uint8_t k[] = {0xE0, 0xE1, 0xFA, 0xFC, 0xE0}; put({0xD9, k[r_.below(5)]}); return; }     // fchs fabs fsqrt frndint
        case 12: case 13: case 14: return store();
        case 15: case 16: return compare();
        case 17: put({0xD9, 0x2D}, kControls + 2 * r_.below(16)); return;  // fldcw: other precision, other direction
        case 18: move_if(); return;
        default: rare(); return;
        }
    }

private:
    Random r_;
    int products_ = 0;
    uint32_t room_ = 0;

    void put(const Bytes& b) { code = code + b; }
    void put(const Bytes& b, uint32_t address) { code = code + b + word_bytes(address); }
    unsigned place() { return r_.one_in(6) ? r_.below(8) : r_.below(4); }
    uint32_t room() { room_ += 16; return kRoom + (room_ & 0x1F0); }
    // add mul sub subr div divr, as digits of the opcode
    unsigned operation() {
        static constexpr uint8_t k[] = {0, 1, 4, 5, 6, 7};
        const unsigned o = k[products_ < 2 ? r_.below(6) : 2 * r_.below(2)];
        if (o != 0 && o != 4 && o != 5) ++products_;
        return o;
    }

    void load() {
        switch (r_.below(8)) {
        case 0: case 1: put({0xDD, 0x05}, kDoubles + 8 * r_.below(32)); return;
        case 2: case 3: put({0xD9, 0x05}, kFloats + 4 * r_.below(32)); return;
        case 4: put({0xDB, 0x05}, kInts + 4 * r_.below(32)); return;
        case 5: put({0xDF, 0x05}, kShorts + 2 * r_.below(32)); return;
        case 6: put({0xD9, uint8_t(0xC0 | place())}); return;
        default: put({0xD9, uint8_t(r_.one_in(2) ? 0xE8 : 0xEE)}); return;     // fld1 fldz
        }
    }
    void with_registers() {
        static constexpr uint8_t kForms[] = {0xD8, 0xDC, 0xDE};           // st0 with st(i); st(i) with st0; the same and a pop
        const uint8_t form = kForms[r_.below(3)];
        const unsigned o = operation();
        put({form, uint8_t(0xC0 | o << 3 | (form == 0xD8 ? place() : 1 + r_.below(3)))});
    }
    void with_memory() {
        const uint8_t digit = uint8_t(operation() << 3 | 5);
        switch (r_.below(4)) {
        case 0: put({0xDC, digit}, kDoubles + 8 * r_.below(32)); return;
        case 1: put({0xD8, digit}, kFloats + 4 * r_.below(32)); return;
        case 2: put({0xDA, digit}, kInts + 4 * r_.below(32)); return;
        default: put({0xDE, digit}, kShorts + 2 * r_.below(32)); return;
        }
    }
    void store() {
        static constexpr uint8_t kForms[][2] = {{0xD9, 0x1D}, {0xD9, 0x15}, {0xDD, 0x1D}, {0xDD, 0x15}, {0xDB, 0x3D}, {0xDB, 0x1D}, {0xDB, 0x15}, {0xDF, 0x1D}, {0xDF, 0x3D}, {0xDF, 0x15}};
        if (r_.one_in(4)) return put({0xDD, uint8_t((r_.one_in(3) ? 0xD0 : 0xD8) | place())});      // fst fstp
        const uint8_t* const f = kForms[r_.below(10)];                    // floats, doubles, 80 bits, integers of 32, 16 and 64 bits
        put({f[0], f[1]}, room());
    }
    void compare() {
        compares = true;
        const uint8_t i = uint8_t(place());
        switch (r_.below(10)) {
        case 0: put({0xDB, uint8_t(0xF0 | i)}); return;                  // fcomi
        case 1: put({0xDF, uint8_t(0xF0 | i)}); return;
        case 2: put({0xDB, uint8_t(0xE8 | i)}); return;
        case 3: put({0xDF, uint8_t(0xE8 | i)}); return;
        case 4: put({0xD8, uint8_t(0xD0 | i)}); break;                   // fcom fcomp fucom fucomp fucompp fcomp m32
        case 5: put({0xD8, uint8_t(0xD8 | i)}); break;
        case 6: put({0xDD, uint8_t(0xE0 | i)}); break;
        case 7: put({0xDD, uint8_t(0xE8 | i)}); break;
        case 8: put({0xDA, 0xE9}); break;
        default: put({0xD8, 0x1D}, kFloats + 4 * r_.below(32)); break;
        }
        if (r_.one_in(2)) return put({0xDF, 0xE0, 0x9E});                 // fnstsw ax; sahf
        static constexpr uint8_t kMasks[] = {0x01, 0x05, 0x41, 0x44, 0x45, 0x40};
        put({0xDF, 0xE0, 0xF6, 0xC4, kMasks[r_.below(6)], uint8_t(r_.one_in(2) ? 0x74 : 0x7B), 0x02, 0xD9, 0xE0, 0x9E});    // test ah, n; jz or jnp over fchs; sahf: every flag is defined again
    }
    void move_if() {
        put({uint8_t(0xDA | r_.below(2)), uint8_t(0xC0 | r_.below(4) << 3 | place())});
    }
    void rare() {
        switch (r_.below(6)) {
        case 0: put({0xD9, 0xF6}); return;                              // fdecstp fincstp ffree fnclex
        case 1: put({0xD9, 0xF7}); return;
        case 2: put({0xDD, uint8_t(0xC0 | place())}); return;
        case 3: put({0xDB, 0xE2}); return;
        case 4: put({0xD9, 0x3D}, room()); return;                       // fnstcw
        default: put({0x9B}); return;
        }
    }
};

Case floating() {
    Case how;
    how.hold[4] = Hold::Stack;
    how.plant = Plant::Pool;
    how.unit = Unit::X87;
    how.flags = 0x8D5;
    how.c1 = 2;
    how.status = 1;
    how.runs = 24;
    return how;
}

}  // namespace

void add_x87_sequences(Forms& forms) {
    for (unsigned n = 0; n < 1500; ++n) {
        Run run(5000 + n);
        for (unsigned k = 0; k < 3 + n % 8; ++k) run.step();
        forms.add(run.code, floating());
    }
    // 64-bit integers that only pass through, and the constants.
    const Bytes load{0xDF, 0x2D}, store{0xDF, 0x3D}, a = word_bytes(kLongs), b = word_bytes(kLongs + 8), to = word_bytes(kRoom), next = word_bytes(kRoom + 8);
    const auto add = [&](const Bytes& code) { forms.add(code, floating()); };
    add(load + a + store + to);
    add(load + a + Bytes{0xD9, 0xE0} + store + to);                          // fchs
    add(load + a + Bytes{0xD9, 0xE1} + store + to);                          // fabs
    add(load + a + load + b + Bytes{0xD9, 0xC9} + store + to + store + next);     // fxch
    add(load + a + Bytes{0xD9, 0xC0} + store + to + store + next);           // fld st0
    add(load + a + Bytes{0xD9, 0xFC} + store + to);                          // frndint
    add(load + a + Bytes{0xDD, 0xD2} + store + to + Bytes{0xD9, 0xC9} + store + next);      // fst st2; fistp; fxch; fistp
    add(load + a + Bytes{0xDB, 0x3D} + to + Bytes{0xDB, 0x2D} + to + store + next);         // through 80 bits
    add(load + a + load + b + Bytes{0xDF, 0xF1} + store + to);                // fcomip of two integers
    add(load + a + Bytes{0xDF, 0x35} + to);                                  // fbstp
    // _ftol: the rounding goes to zero for one store and comes back.
    add(Bytes{0xD9, 0x3D} + to + Bytes{0x66, 0xA1} + to + Bytes{0x80, 0xCC, 0x0C, 0x66, 0xA3} + next + Bytes{0xD9, 0x2D} + next + store + word_bytes(kRoom + 16) + Bytes{0xD9, 0x2D} + to);
    forms.all.back().how.flags = 0x8D5 & ~0x10u;
}

}  // namespace insn
