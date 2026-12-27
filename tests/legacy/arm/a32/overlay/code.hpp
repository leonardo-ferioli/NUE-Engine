// The resident program at 0x00101000 copies an overlay from where it is stored to where it runs, word by word, and calls it. Both know each other's addresses, as the parts of
// a title that were linked together do.
#pragma once
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

namespace overlay_test {
using namespace arm_test;
using nue::legacy::arm::Isa;
using nue::legacy::arm::Program;
using nue::legacy::arm::Segment;

inline constexpr uint32_t kResident = 0x00101000, kHelp = kResident, kPlay = kResident + 0x40, kCopies = kResident + 0x100;     // where its functions are
inline constexpr uint32_t kPlace = 0x00140000, kPart = kPlace + 0x100, kStored = 0x00160000, kStoredEach = 0x1000;              // where overlays run, and lie
inline constexpr uint32_t kBytes = 0x200;                                                                                       // of the two large ones

inline Program finish(A32Asm& a, const char* name, uint32_t address, int32_t overlay, const std::vector<const char*>& functions, bool stored_at_all) {
    Program p;
    p.name = name;
    p.isa = Isa::V5TE;
    p.overlay = overlay;
    for (const char* f : functions) p.functions.push_back({a.address(f), 0, f, false});
    Segment s;
    s.name = name;
    s.address = address;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    if (stored_at_all) s.stored_at = kStored + uint32_t(overlay) * kStoredEach;
    p.segments.push_back(std::move(s));
    return p;
}
inline void to(A32Asm& a, uint32_t address) { while (a.here() < address) a.word(0xE1A00000); if (a.here() != address) throw std::runtime_error("too long"); }

inline Program resident() {
    A32Asm a(kResident);
    a.label("help");                                // r0 + 1000: what overlays call
    a.add(0, 0, imm(1000));
    a.bx(14);
    to(a, kPlay);
    a.label("play");                                // play(x, stored, address, bytes): loads and calls it
    a.push(0x4070);
    a.mov(4, reg(0));
    a.mov(5, reg(2));
    a.mov(0, reg(2));
    a.mov(2, reg(3));
    a.bl("copies");
    a.mov(0, reg(4));
    a.blx_reg(5);                                   // through a pointer
    a.mov(6, reg(0));
    a.ldr_value(12, kPlace);
    a.mov(0, imm(1));
    a.blx_reg(12);                                  // whatever is at the start of the place now
    a.add(0, 0, reg(6, LSL, 16));
    a.pop(0x8070);
    a.pool();
    to(a, kCopies);
    a.label("copies");                              // copies(to, from, bytes)
    a.mem(Mem::LDR, 3, 1, 4, At::Post);
    a.mem(Mem::STR, 3, 0, 4, At::Post);
    a.subs(2, 2, imm(4));
    a.b("copies", NE);
    a.bx(14);
    return finish(a, "resident", kResident, -1, {"help", "play", "copies"}, false);
}
// Two overlays for one place. Their first function has the same bytes in both and calls the second one, which has not; the third lies where `part` goes.
inline Program large(bool second) {
    A32Asm a(kPlace);
    a.label("enter");                               // inner(x) + 1000
    a.push(0x4000);
    a.bl("inner");
    a.word(0xEB000000 | ((kHelp - (a.here() + 8)) >> 2 & 0xFFFFFF));        // bl help, in the resident program
    a.pop(0x8000);
    to(a, kPlace + 0x40);
    a.label("inner");                               // 2 x + 1, or 3 x + 5
    a.add(0, 0, reg(0, LSL, second ? 1 : 0));
    a.add(0, 0, imm(second ? 5 : 1));
    a.bx(14);
    to(a, kPart);
    a.label("last");
    a.mov(0, imm(second ? 22 : 11));
    a.bx(14);
    to(a, kPlace + kBytes);
    return finish(a, second ? "ov_two" : "ov_one", kPlace, second ? 1 : 0, {"enter", "inner", "last"}, true);
}
inline Program part() {
    A32Asm a(kPart);
    a.label("alone");                               // x + 7000
    a.push(0x4000);
    a.add(0, 0, imm(6000 & 0xFF0));
    a.add(0, 0, imm(6000 & ~0xFF0u));
    a.word(0xEB000000 | ((kHelp - (a.here() + 8)) >> 2 & 0xFFFFFF));
    a.pop(0x8000);
    return finish(a, "ov_part", kPart, 2, {"alone"}, true);
}

}  // namespace overlay_test
