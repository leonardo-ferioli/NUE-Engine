// Where armajitto's interpreters say something else than the recorded cases of the ARM7TDMI, or than the descriptions of the ARM946E-S, for which nothing is recorded.
#include "suites/a32/oracle/oracle.hpp"

#include <bit>
#include <cstddef>

namespace arm_suite {
namespace {

using namespace nue::legacy::arm;

bool holds(uint32_t cond, uint32_t cpsr) {
    const bool n = cpsr >> 31, z = cpsr >> 30 & 1, c = cpsr >> 29 & 1, v = cpsr >> 28 & 1;
    switch (cond >> 1) {
        case 0: return z != bool(cond & 1);
        case 1: return c != bool(cond & 1);
        case 2: return n != bool(cond & 1);
        case 3: return v != bool(cond & 1);
        case 4: return (c && !z) != bool(cond & 1);
        case 5: return (n == v) != bool(cond & 1);
        case 6: return (!z && n == v) != bool(cond & 1);
        default: return true;                               // always; 15 is a space of its own on the ARMv5 and not in the programs of the ARMv4
    }
}
// Data processing: not the multiplications and transfers in the same space, nor what stands in place of comparisons that set no flags.
bool data_processing(uint32_t w) { return !(w >> 26 & 3) && !(!(w >> 25 & 1) && (w & 0x90) == 0x90) && (w & 0x01900000) != 0x01000000; }

}  // namespace

const char* correction_name(Correction k) {
    static constexpr const char* kNames[] = {"none", "the base in the list of stm", "^ and a base that moves", "movs pc and its relatives", "msr", "ldrh at an odd address", "ldrt and its relatives", "coprocessor 14"};
    static_assert(sizeof kNames / sizeof *kNames == size_t(Correction::Count));
    return kNames[size_t(k)];
}

uint32_t Oracle::data_read(uint32_t address, uint32_t bytes) {
    uint32_t value = 0;
    if (!memory_.read(address, bytes, value)) missing_ = true;
    return value;
}
void Oracle::data_write(uint32_t address, uint32_t bytes, uint32_t value) {
    if (writes_++ == corrected_) value = correction_;
    if (!memory_.write(address, bytes, value)) missing_ = true;
}

// ldm and stm.
//   The base in the list of an stm: armajitto stores where the base goes, also when it does not move, for both processors. Recorded: as it was when it is the first of the
//   list or does not move, otherwise as it is afterwards. The ARM9 stores it as it was (GBATEK, and other emulators the same).
//   ^ with a base that moves: armajitto moves the register of the mode that runs. Recorded: the one of user mode, which is what the instruction is about. With pc in an
//   ldm the base is a register of the mode before the return, not of the one after it. The ARM9 is left as it is: nothing is recorded.
void Oracle::block(State& s, uint32_t w) {
    const uint32_t list = w & 0xFFFF, rn = w >> 16 & 15, bytes = uint32_t(std::popcount(list)) * 4, mode = s.cpsr & kModeBits;
    const bool load = w >> 20 & 1, moves = w >> 21 & 1, user = (w >> 22 & 1) && !(load && list >> 15), listed = list >> rn & 1;
    const uint32_t old = reg(s, mode, rn), next = w >> 23 & 1 ? old + bytes : old - bytes;
    if (moves && (w >> 22 & 1)) kind_ = Correction::UserBase;
    if (!load && listed) {
        kind_ = Correction::StoredBase;
        corrected_ = uint32_t(std::popcount(list & ((1u << rn) - 1)));
        correction_ = !v5_ && moves && corrected_ ? next : reg(s, user ? uint32_t(kModeUser) : mode, rn);
    }
    State before = s;
    execute(s, w);
    if (v5_ || !moves || !(w >> 22 & 1) || (load && listed)) return;
    if (user) {
        if (&reg(s, mode, rn) == &reg(s, kModeUser, rn)) return;
        reg(s, mode, rn) = old;
        reg(s, kModeUser, rn) = next;
    } else {
        const uint32_t after = s.cpsr & kModeBits;
        reg(s, after, rn) = reg(before, after, rn);
        reg(s, mode, rn) = next;
    }
}

// movs pc, lr and its relatives. armajitto takes the saved status register first and computes with its carry (adcs pc). So the result is made in r0 and goes to pc from
// there. In user and system mode, which have no saved status register, the ARM7 sets the flags of the result.
void Oracle::into_pc(State& s, uint32_t w) {
    kind_ = Correction::IntoPc;
    State value = s, back = s;
    execute(value, w & ~0xF000u);
    back.r[0] = value.r[0];
    execute(back, (w & 0xF0000000) | 0x01B0F000);                               // movs pc, r0
    back.r[0] = s.r[0];
    if (!v5_ && !has_saved_status(s.cpsr)) back.cpsr = (back.cpsr & ~kFlags) | (value.cpsr & kFlags);
    s = back;
}

// msr of the status register that runs. armajitto lets user mode change its mode, writes the reserved bits, and takes a mode whose highest bit is 0; recorded: user mode
// has the flags alone, and that bit is always 1. T is not for msr to change.
void Oracle::status(State& s, uint32_t w) {
    kind_ = Correction::Status;
    const uint32_t mode = s.cpsr & kModeBits, turn = (w >> 8 & 15) * 2;
    const uint32_t v = w >> 25 & 1 ? std::rotr(w & 0xFF, int(turn)) : reg(s, mode, w & 15);
    const uint32_t fields = w >> 16 & (mode == kModeUser ? 8 : 9), kept = s.r[0];
    s.r[0] = (v & (kFlags | kSticky | kFiqOff | kIrqOff | kModeBits)) | 0x10;
    execute(s, 0xE120F000 | fields << 16);                                      // msr cpsr_<fields>, r0. Without a field it is nothing
    s.r[0] = kept;
}

// ldrh at an odd address: the ARM7 turns the halfword as a word, so that its lower byte becomes the highest of the register. armajitto turns 16 bits.
void Oracle::odd_halfword(State& s, uint32_t w) {
    kind_ = Correction::OddHalfword;
    const bool in_thumb = thumb(s);
    const uint32_t mode = s.cpsr & kModeBits, at = in_thumb ? w & 7 : w >> 12 & 15;
    uint32_t address = 0;
    if (in_thumb) address = s.r[w >> 3 & 7] + ((w & 0xF000) == 0x8000 ? (w >> 6 & 31) * 2 : s.r[w >> 6 & 7]);
    else {
        const uint32_t rn = w >> 16 & 15, offset = w >> 22 & 1 ? (w >> 4 & 0xF0) | (w & 15) : reg(s, mode, w & 15);
        address = rn == 15 ? s.r[15] + 8 : reg(s, mode, rn);
        if (w >> 24 & 1) address += w >> 23 & 1 ? offset : 0 - offset;
    }
    execute(s, w);
    if (address & 1) { uint32_t& r = reg(s, mode, at); r = (r & 0xFF) | (r >> 8 & 0xFF) << 24; }
}

bool Oracle::step(State& s) {
    const uint32_t w = memory_.fetch(s.r[15], thumb(s) ? 2 : 4);
    missing_ = false;
    writes_ = 0;
    corrected_ = ~0u;
    kind_ = Correction::None;
    if (as_it_is_) {
        if (thumb(s) || holds(w >> 28, s.cpsr)) execute(s, w);
        else s.r[15] += 4;
        return !missing_;
    }
    if (!v5_ && thumb(s) && ((w & 0xF800) == 0x8800 || (w & 0xFE00) == 0x5A00)) odd_halfword(s, w);
    else if (thumb(s)) {
        // stm rb!, {.., rb, ..} on the ARM9: rb as it was, as in ARM state.
        const uint32_t rb = w >> 8 & 7, before = w & ((1u << rb) - 1);
        if (v5_ && (w & 0xF800) == 0xC000 && (w >> rb & 1) && before) { kind_ = Correction::StoredBase; corrected_ = uint32_t(std::popcount(before)); correction_ = s.r[rb]; }
        execute(s, w);
    } else if (!holds(w >> 28, s.cpsr)) s.r[15] += 4;
    else if ((w & 0x0E000000) == 0x08000000) block(s, w);
    else if (!v5_ && (w & 0x0E1000F0) == 0x001000B0) odd_halfword(s, w);
    else if (data_processing(w) && (w & 0x0010F000) == 0x0010F000 && (w & 0x01800000) != 0x01000000) into_pc(s, w);
    else if ((w & 0x0FF0FFF0) == 0x0120F000 || (w & 0x0FF0F000) == 0x0320F000) status(s, w);
    // ldrt and its relatives: armajitto takes the registers of user mode (all of them on the ARM7, the one that is moved on the ARM9). Recorded: those of the mode that
    // runs. User mode is for the memory to look at, and there is nothing here that would.
    else if ((w & 0x0D200000) == 0x04200000 && (w & 0x02000010) != 0x02000010) { kind_ = Correction::UserTransfer; execute(s, w & ~(1u << 21)); }
    // Coprocessor 14 of the ARM7 answers in armajitto. Recorded: an undefined instruction, as with every other number.
    else if (!v5_ && (w & 0x0F000F00) == 0x0E000E00) { kind_ = Correction::Coprocessor14; execute(s, w & ~0xF00u); }
    else execute(s, w);
    return !missing_;
}

bool Oracle::run(State& s, uint32_t until, uint32_t most) {
    for (uint32_t n = 0; n < most; ++n) {
        if (!step(s)) return false;
        if ((s.r[15] & ~3u) == until && !thumb(s)) return true;
    }
    return false;
}

std::unique_ptr<Oracle> interpreter(Isa isa, Memory& memory) { return isa == Isa::V4T ? interpreter_v4t(memory) : interpreter_v5te(memory); }

}  // namespace arm_suite
