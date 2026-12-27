// ldmxcsr, and the instructions that store and load the state of the processor in one piece: fxsave, xsave and their kin (nue_legacy/x64/x64_system.h). The image:
//
//     0   control word, status word, one byte with a bit per register in use, 0, then the last instruction, its opcode and its operand: 0 here, since nobody keeps them
//    24   MXCSR, and which of its bits exist
//    32   st(0) to st(7), 16 bytes each, of which 10 are the register
//   160   xmm0 to xmm15
//   416   nothing: the program may keep something of its own there
//   512   the header of xsave: which parts the image has, one bit each, then 56 bytes that have to be 0
//   576   the upper halves of ymm0 to ymm15
//
// What is written when, down to the bytes that are left alone, is as a processor of AMD has it (recomp/notes/system.md).
#include "nue_legacy/x64/runtime.hpp"

namespace {

enum Part : uint64_t { kX87 = 1, kSse = 2, kAvx = 4, kParts = 7 };                       // of xsave: XCR0, as xgetbv gives it
constexpr uint64_t kMxcsr = 24, kStack = 32, kXmm = 160, kHeader = 512, kYmm = 576;

uint64_t asked_for(const X64Context& c) { return ((c.r[X64_RDX] << 32) | uint32_t(c.r[X64_RAX])) & kParts; }

void save_x87(const X64Context& c, uint64_t to) {
    x64_store_plain<uint16_t>(to, c.fcw);
    x64_store_plain<uint16_t>(to + 2, x64_fnstsw(c));
    x64_store_plain<uint32_t>(to + 4, c.ftag);
    x64_store_plain<uint64_t>(to + 8, 0);
    x64_store_plain<uint64_t>(to + 16, 0);
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t image[16] = {};
        std::memcpy(image, c.st[(c.ftop + i) & 7].b, 10);
        std::memcpy(X64_MEM(to + kStack + 16 * i), image, sizeof image);
    }
}
void load_x87(X64Context& c, uint64_t from) {
    x64_fldcw(c, x64_load_plain<uint16_t>(from));
    x64_set_fsw(c, x64_load_plain<uint16_t>(from + 2));
    c.ftag = x64_load_plain<uint8_t>(from + 4);
    for (unsigned i = 0; i < 8; ++i) {
        X64St& r = c.st[(c.ftop + i) & 7];
        std::memset(r.b, 0, sizeof r.b);
        std::memcpy(r.b, X64_MEM(from + kStack + 16 * i), 10);
    }
}
void start_x87(X64Context& c) {
    x64_fninit(c);
    for (X64St& r : c.st) std::memset(r.b, 0, sizeof r.b);
}
bool at_start_x87(const X64Context& c) {               // fninit leaves the registers alone, and a number in one that is free is enough for the unit to count as used
    uint8_t any = 0;
    for (const X64St& r : c.st) for (const uint8_t b : r.b) any |= b;
    return c.fcw == 0x037F && c.fsw == 0 && c.ftop == 0 && c.ftag == 0 && any == 0;
}

void save_mxcsr(const X64Context& c, uint64_t to) {
    x64_store_plain<uint32_t>(to + kMxcsr, c.mxcsr);
    x64_store_plain<uint32_t>(to + kMxcsr + 4, kX64MxcsrBits);
}
void set_mxcsr(X64Context& c, uint32_t value) {
    c.mxcsr = value;
    nue::legacy::x64::apply_mxcsr(value);
}
// Before anything is loaded: a refused instruction changes nothing.
void check_mxcsr(X64Context& c, uint32_t value, uint64_t instruction) {
    if (value & ~kX64MxcsrBits) x64_trap(c, instruction, "general protection fault: MXCSR would get bits that it does not have");
}

void save_xmm(const X64Context& c, uint64_t to) { for (unsigned i = 0; i < 16; ++i) std::memcpy(X64_MEM(to + kXmm + 16 * i), c.v[i].b, 16); }
void load_xmm(X64Context& c, uint64_t from) { for (unsigned i = 0; i < 16; ++i) std::memcpy(c.v[i].b, X64_MEM(from + kXmm + 16 * i), 16); }

void save_parts(const X64Context& c, uint64_t to, bool leave_out_what_is_at_start) {
    const uint64_t asked = asked_for(c);
    uint64_t has = asked;                              // the processor does not look whether the vectors are 0: they always count as used
    if ((asked & kX87) && at_start_x87(c)) has &= ~uint64_t(kX87);
    if (leave_out_what_is_at_start ? has & kX87 : asked & kX87) save_x87(c, to);
    if (asked & (kSse | kAvx)) save_mxcsr(c, to);
    if (asked & kSse) save_xmm(c, to);
    if (asked & kAvx) for (unsigned i = 0; i < 16; ++i) std::memcpy(X64_MEM(to + kYmm + 16 * i), c.v[i].b + 16, 16);
    x64_store_plain<uint64_t>(to + kHeader, (x64_load_plain<uint64_t>(to + kHeader) & ~asked) | has);       // the bits of parts that nobody asked for stay
}

}  // namespace

void x64_ldmxcsr(X64Context& c, uint32_t value, uint64_t instruction) {
    check_mxcsr(c, value, instruction);
    set_mxcsr(c, value);
}

void x64_fxsave(const X64Context& c, uint64_t address) {
    save_x87(c, address);
    save_mxcsr(c, address);
    save_xmm(c, address);
}
void x64_fxrstor(X64Context& c, uint64_t address, uint64_t instruction) {
    const uint32_t mxcsr = x64_load_plain<uint32_t>(address + kMxcsr);
    check_mxcsr(c, mxcsr, instruction);
    load_x87(c, address);
    load_xmm(c, address);
    set_mxcsr(c, mxcsr);
}

void x64_xsave(const X64Context& c, uint64_t address) { save_parts(c, address, false); }
void x64_xsaveopt(const X64Context& c, uint64_t address) { save_parts(c, address, true); }
// A part that is asked for and not in the image starts again: the unit as fninit leaves it, the vectors 0. MXCSR has no such start; it comes from the image whenever one of the
// two parts of the vectors is asked for.
void x64_xrstor(X64Context& c, uint64_t address, uint64_t instruction) {
    const uint64_t asked = asked_for(c), has = x64_load_plain<uint64_t>(address + kHeader);
    if ((has & ~uint64_t(kParts)) || x64_load_plain<uint64_t>(address + kHeader + 8) || x64_load_plain<uint64_t>(address + kHeader + 16))
        x64_trap(c, instruction, "general protection fault: the header of the xsave image names what this processor does not have");
    const uint32_t mxcsr = x64_load_plain<uint32_t>(address + kMxcsr);
    if (asked & (kSse | kAvx)) check_mxcsr(c, mxcsr, instruction);

    if (asked & has & kX87) load_x87(c, address);
    else if (asked & kX87) start_x87(c);
    if (asked & has & kSse) load_xmm(c, address);
    else if (asked & kSse) for (V256& v : c.v) std::memset(v.b, 0, 16);
    if (asked & has & kAvx) for (unsigned i = 0; i < 16; ++i) std::memcpy(c.v[i].b + 16, X64_MEM(address + kYmm + 16 * i), 16);
    else if (asked & kAvx) for (V256& v : c.v) std::memset(v.b + 16, 0, 16);
    if (asked & (kSse | kAvx)) set_mxcsr(c, mxcsr);
}
