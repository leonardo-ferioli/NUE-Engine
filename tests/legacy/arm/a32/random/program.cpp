// The instructions at random. A word is drawn within a class and kept when NUE's decoder reads it as one of that class that runs by itself; the interpreter decodes it anew.
#include "a32/random/program.hpp"

#include "a32/instr.hpp"
#include "a32/random/builder.hpp"

#include <stdexcept>

namespace random_guest {
namespace {

using namespace nue::legacy::arm;
using tool::a32::Instr;
using tool::a32::Op;

bool pair(const Instr& i) { return i.op == Op::Ldrd || i.op == Op::Strd; }
bool memory(const Instr& i) { return i.loads() || i.stores() || i.op == Op::Ldm || i.op == Op::Stm || i.op == Op::Swp || i.op == Op::Swpb; }

// Can an instruction stand alone in a function that ends in bx lr? It does not go anywhere, it leaves lr alone, and what it does is defined for this processor.
bool stands_alone(const Instr& i) {
    switch (i.op) {
        case Op::Undefined: case Op::B: case Op::Bl: case Op::Bx: case Op::Blx: case Op::BlFirst: case Op::BlSecond: case Op::BlxSecond:
        case Op::Svc: case Op::Bkpt: case Op::Cdp: case Op::Ldc: case Op::Stc: case Op::Mrrc: case Op::Mcrr: return false;
        case Op::Mrc: return i.cp == 15 && i.rd != 14;
        case Op::Mcr: return i.cp == 15 && i.op1 == 0 && (i.crn == 2 || i.crn == 3 || i.crn == 5 || i.crn == 6);  // not those that move memory of the ARM9
        case Op::Msr: return !i.saved && i.fields == 8;
        case Op::Stm: return i.rn != 14;
        case Op::Ldm: return i.rn != 14 && !(i.list & 0xC000);
        default: break;
    }
    if (i.writes_pc()) return false;
    if (memory(i)) {
        if (i.rn == 15) return false;                                                       // it would read or write the code: literals have functions of their own
        if (i.rn == 14 || i.rm == 14 || i.rm == i.rn) return false;                         // lr is no address, and twice an address leads out of the data
        if (pair(i) && (i.has_imm && (i.imm & 3))) return false;                            // what a pair at an odd address does is not known of the ARM9
        if (pair(i) && i.writeback && (i.rn == i.rd || i.rn == i.rd2)) return false;        // nor this
        if (i.stores()) return true;
    }
    return i.rd != 14 && i.rd2 != 14;
}

// Those whose first operand is an address.
uint32_t bases(const Instr& i) { return memory(i) ? 1u << i.rn : 0; }
uint32_t small(const Instr& i) { return (i.loads() || i.stores()) && i.rm >= 0 ? 1u << i.rm : 0; }

enum Class { DataProcessing, Transfer, Block, Multiply, Signal, Status, kClasses };

uint32_t draw(Random& r, Class k, uint32_t conditional) {
    const uint32_t cond = r.percent(conditional) ? r.below(14) : 14;
    uint32_t w = 0;
    switch (k) {
        case DataProcessing:
            w = r.bits(26);
            if (!(w & 0x02000000) && (w & 0x10)) w &= ~0x80u;                               // a shift by a register
            if ((w >> 23 & 3) == 2) w = (w | 0x00100000) & ~0xF000u;                        // a comparison: it has no rd
            else if ((w >> 21 & 13) == 13) w &= ~0x000F0000u;                               // mov, mvn: no rn
            break;
        case Transfer:
            w = 0x04000000 | (r.bits(26) & 0x03FFFFEF);
            if (w & 0x02000000) { if (r.percent(70)) w = (w & ~0xF80u) | r.below(4) << 7; }
            else if (r.percent(70)) w &= ~0xF00u;
            break;
        case Block: w = 0x08000000 | (r.bits(25) & 0x01FF0000) | (r.bits(16) & r.bits(16)); break;
        case Multiply:                                                                      // and swp, halfwords, pairs
            w = (r.bits(25) & 0x01FFFF0F) | 0x90 | r.bits(2) << 5;
            if ((w & 0x60) && !(w & 0x00400000)) w &= ~0xF00u;
            if (!(w & 0x60)) {
                if (w & 0x01000000) w &= ~0x00B00F00u;                                      // swp
                else if (!(w & 0x00E00000)) w &= ~0xF000u;                                  // mul
            }
            break;
        case Signal: {                                                                      // ARMv5TE: halves of registers, saturation, clz
            static constexpr uint32_t kForms[] = {0x80, 0xA0, 0xC0, 0xE0, 0x50, 0x10};
            w = 0x01000000 | (r.bits(24) & 0x006FFF0F) | kForms[r.below(6)];
            if ((w & 0xF0) == 0x10) w |= 0x006F0F00;
            else if ((w & 0xF0) == 0x50) w &= ~0xF00u;
            else if ((w & 0x00600000) == 0x00600000 || (w & 0x00600020) == 0x00200020) w &= ~0xF000u;    // smul, smulw: nothing is added
            break;
        }
        default:
            switch (r.below(3)) {
                case 0: w = 0x010F0000 | r.below(13) << 12; break;
                case 1: w = r.percent(50) ? 0x0128F000 | r.below(13) : 0x0328F000 | r.bits(12); break;
                default: w = 0x0E000F10 | r.bits(4) << 20 | r.bits(4) << 16 | r.below(16) << 12 | r.bits(3) << 5 | r.bits(4); break;
            }
            break;
    }
    return cond << 28 | w;
}

class Maker {
public:
    explicit Maker(Isa isa) : isa_(isa), v5_(isa == Isa::V5TE), random_(v5_ ? 0x946E5 : 0x7D7D1) {}
    Guest make() {
        // What a planted error of the flags needs comes first: a test compiles the first file again (guest.cmake).
        for (int n = 0; n < 150; ++n) branches(n);
        for (int n = 0; n < 150; ++n) sequence(n);
        for (int n = 0; n < 120; ++n) thumb_sequence(n);
        control_flow(b_, v5_);
        literals();
        single(DataProcessing, 900, "data processing");
        single(Transfer, 500, "single transfers");
        single(Block, 250, "block transfers");
        single(Multiply, 400, "multiplications, swaps, halfwords");
        if (v5_) single(Signal, 200, "saturation and halves");
        single(Status, v5_ ? 120 : 60, "status register and coprocessor");
        thumb_single(900);
        for (int n = 0; n < kLeaves; ++n) leaf(n);
        for (int n = 0; n < 120; ++n) calls(n);
        for (int n = 0; n < kLeaves; ++n) thumb_leaf(n);
        for (int n = 0; n < 60; ++n) thumb_calls(n);
        return {b_.finish(), std::move(b_.functions)};
    }

private:
    Instr arm(uint32_t w) const { return tool::a32::decode_arm(b_.here(), w, isa_); }
    Instr thumb(uint32_t h) const { return tool::a32::decode_thumb(b_.here(), uint16_t(h), 0, isa_); }

    void single(Class k, int count, const char* kind) {
        for (int made = 0, tries = 0; made < count; ++tries) {
            if (tries > count * 1000) throw std::runtime_error(std::string("too few of ") + kind);
            b_.align(4);
            const uint32_t w = draw(random_, k, 20);
            const Instr i = arm(w);
            if (!stands_alone(i)) continue;
            Tested& f = b_.begin(kind, format(i), false, bases(i), small(i));
            f.aligned = pair(i);
            b_.word(w);
            b_.bx(14);
            ++made;
        }
    }
    void thumb_single(int count) {
        for (int made = 0; made < count;) {
            b_.align(4);
            const uint32_t h = random_.bits(16);
            const Instr i = thumb(h);
            if (!stands_alone(i) || i.size != 2) continue;
            b_.begin("Thumb", "thumb " + format(i), true, bases(i), small(i));
            b_.half(h);
            b_.t_bx(14);
            ++made;
        }
    }

    // What sequences are made of: no memory, nothing about sp, lr and pc.
    bool plain(const Instr& i) const {
        if (!stands_alone(i) || memory(i) || i.op == Op::Mrc || i.op == Op::Mcr) return false;
        for (const int n : {int(i.rd), int(i.rd2), int(i.rn), int(i.rm), int(i.rs)}) if (n >= 13) return false;
        return true;
    }
    void any_arm(uint32_t conditional) {
        for (;;) {
            const uint32_t kind = random_.below(100);
            const uint32_t w = draw(random_, kind < 78 ? DataProcessing : kind < 88 ? Multiply : kind < 94 ? Signal : Status, conditional);
            if (!plain(arm(w))) continue;
            b_.word(w);
            return;
        }
    }
    void any_thumb() {
        for (;;) {
            const uint32_t h = random_.bits(16);
            const Instr i = thumb(h);
            if (i.size != 2 || !plain(i)) continue;
            b_.half(h);
            return;
        }
    }
    // Which flags are written depends on who reads them later: that is what these are for.
    void sequence(int n) {
        b_.begin("sequences", "sequence " + std::to_string(n));
        for (uint32_t k = 3 + random_.below(8); k; --k) any_arm(35);
        b_.bx(14);
    }
    void branches(int n) {
        b_.begin("sequences with branches", "branches " + std::to_string(n));
        const std::string label = "branches " + std::to_string(n) + ", ";
        const uint32_t count = 4 + random_.below(9);
        for (uint32_t k = 0; k < count; ++k) {
            if (random_.percent(30)) b_.b(label + std::to_string(k + 1 + random_.below(count - k)), arm_test::Cond(random_.below(15)));
            else any_arm(25);
            b_.label(label + std::to_string(k + 1));
        }
        b_.bx(14);
    }
    void thumb_sequence(int n) {
        b_.begin("Thumb sequences", "thumb sequence " + std::to_string(n), true);
        const std::string label = "thumb " + std::to_string(n) + ", ";
        const uint32_t count = 3 + random_.below(9);
        for (uint32_t k = 0; k < count; ++k) {
            if (random_.percent(25)) b_.t_b(label + std::to_string(k + 1 + random_.below(count - k)), arm_test::Cond(random_.below(14)));
            else any_thumb();
            b_.label(label + std::to_string(k + 1));
        }
        b_.t_bx(14);
    }

    // Calls: the recompiler follows the flags into the functions that are called and back out of them. Those are not run by themselves, for what they leave in a flag that no
    // caller reads is not said. Some go on in another one, and some return early.
    static constexpr int kLeaves = 40;
    void leaf(int n) {
        b_.align(4);
        b_.label("leaf " + std::to_string(n));
        for (uint32_t k = 1 + random_.below(6); k; --k) {
            if (random_.percent(15)) b_.bx(14, arm_test::Cond(random_.below(14)));
            any_arm(35);
        }
        if (n + 1 < kLeaves && random_.percent(25)) b_.b("leaf " + std::to_string(n + 1 + int(random_.below(uint32_t(kLeaves - n - 1)))));
        else b_.bx(14);
    }
    void calls(int n) {
        b_.begin("sequences with calls", "calls " + std::to_string(n), false, 1u << 13);
        b_.push(0x4000);
        for (uint32_t k = 3 + random_.below(8); k; --k) {
            if (random_.percent(35)) b_.bl("leaf " + std::to_string(random_.below(uint32_t(kLeaves))), random_.percent(30) ? arm_test::Cond(random_.below(14)) : arm_test::AL);
            else any_arm(35);
        }
        b_.pop(0x4000);
        b_.bx(14);
    }
    void thumb_leaf(int n) {
        b_.align(4);
        b_.label("thumb leaf " + std::to_string(n));
        for (uint32_t k = 1 + random_.below(5); k; --k) any_thumb();
        b_.t_bx(14);
    }
    void thumb_calls(int n) {
        b_.begin("Thumb sequences with calls", "thumb calls " + std::to_string(n), true, 1u << 13);
        b_.t_push(0, true);
        for (uint32_t k = 3 + random_.below(8); k; --k) {
            if (random_.percent(35)) b_.t_bl("thumb leaf " + std::to_string(random_.below(uint32_t(kLeaves))));
            else any_thumb();
        }
        b_.t_pop(8, false);                                                                 // the way back of the ARMv4T, which the ARMv5TE knows too
        b_.t_bx(3);
    }

    // Loads of a constant behind the function, whole and in parts. The recompiler makes a number of each.
    void literals() {
        struct Form { const char* name; uint32_t word, bytes; };
        static constexpr Form kForms[] = {{"ldr", 0xE59F0000, 4}, {"ldrb", 0xE5DF0000, 1}, {"ldrh", 0xE1DF00B0, 2}, {"ldrsb", 0xE1DF00D0, 1}, {"ldrsh", 0xE1DF00F0, 2}};
        for (const Form& form : kForms) {
            for (int n = 0; n < 6; ++n) {
                const uint32_t rd = random_.below(13), offset = random_.below(4 / form.bytes) * form.bytes;
                b_.begin("literals", std::string(form.name) + " r" + std::to_string(rd) + ", [pc, #" + std::to_string(offset) + "]");
                b_.word(form.word | rd << 12 | offset);
                b_.bx(14);
                b_.word(random_.bits(32));
            }
        }
        for (int n = 0; n < 6; ++n) {
            const uint32_t rd = random_.below(8);
            b_.begin("literals", "thumb ldr r" + std::to_string(rd) + ", [pc, #0]", true);
            b_.half(0x4800 | rd << 8);
            b_.t_bx(14);
            b_.word(random_.bits(32));
        }
    }

    Isa isa_;
    bool v5_;
    Random random_;
    Builder b_;
};

}  // namespace

Guest make(Isa isa) { return Maker(isa).make(); }

std::vector<uint8_t> make_data() {
    Random r(7919);
    std::vector<uint8_t> data(kDataBytes);
    for (uint8_t& b : data) b = uint8_t(r.bits(8));
    return data;
}

}  // namespace random_guest
