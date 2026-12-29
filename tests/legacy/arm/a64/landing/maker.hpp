// What the guests of the run time's tests have in common: code at 0, a page of data behind it, and the functions whose names the test asks for.
#pragma once
#include "a64_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>
#include <initializer_list>
#include <utility>

namespace hand_guest {

inline constexpr uint32_t kData = 0x1000, kDataBytes = 0x1000;

struct Import { const char* slot; const char* name; bool weak; };           // slot: a label in the data

inline nue::legacy::arm::Program program(const char* name, arm_test::A64Asm& a, std::initializer_list<const char*> functions, std::initializer_list<Import> imports = {}) {
    using namespace nue::legacy::arm;
    Program p;
    p.name = name;
    p.isa = Isa::A64;
    p.relocatable = true;
    for (const char* f : functions) p.functions.push_back({a.offset(f), 0, f, false});
    for (const Import& i : imports) p.imports.push_back({a.offset(i.slot), "", i.name, false, i.weak});
    Segment text, data;
    text.name = ".text", text.execute = true, text.size = kData, text.bytes = a.finish();
    if (text.bytes.size() > kData) throw std::runtime_error("the code reaches into the data");
    data.name = ".data", data.address = kData, data.write = true, data.size = kDataBytes;
    p.segments = {text, data};
    return p;
}
inline bool written(const nue::legacy::arm::Program& p, const char* folder) {
    std::string error;
    if (nue::legacy::arm::save(p, std::filesystem::path(folder) / p.name, &error)) return true;
    std::fprintf(stderr, "%s: %s\n", p.name.c_str(), error.c_str());
    return false;
}

// setjmp and longjmp as the C library of the console has them, without the floating-point registers.
inline void save_and_leave(arm_test::A64Asm& a) {
    a.label("save");                                                        // save(buffer): 0 now, and what `leave` says when it comes back here
    for (uint32_t r = 19; r < 29; r += 2) a.stp(r, r + 1, 0, int32_t(r - 19) * 8);
    a.stp(29, 30, 0, 80);
    a.add(2, 31, 0);
    a.str(2, 0, 104);
    a.movz(0, 0);
    a.ret();
    a.label("leave");                                                       // leave(buffer, value)
    for (uint32_t r = 19; r < 29; r += 2) a.ldp(r, r + 1, 0, int32_t(r - 19) * 8);
    a.ldp(29, 30, 0, 80);
    a.ldr(2, 0, 104);
    a.add(31, 2, 0);
    a.mov(0, 1);
    a.ret();
}

}  // namespace hand_guest
