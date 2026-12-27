// A program whose functions are named by pointers alone: a table of handlers, a callback in a structure, tiny methods in a row, and beside them data that looks like code:
// text, numbers, words that happen to be addresses of the program. Analysed by test_a32_analysis_pointers.cpp, run by run.cpp.
#pragma once
#include "a32_asm.hpp"
#include "nue_legacy/arm/program.hpp"

namespace pointers_test {
using namespace arm_test;
using nue::legacy::arm::Isa;

struct Pointers {
    nue::legacy::arm::Program program;
    std::map<std::string, uint32_t> at;                                 // keys and addresses by name
};

inline Pointers pointers(Isa isa) {
    A32Asm a(0x08000000);
    const auto arm = [&](const std::string& name) { a.pool(); a.align(4); a.label(name); };

    arm("main");                                                        // main(n, x): handlers[n](x), then the callback of the object with the answer
    a.push(0x4010);
    a.ldr_lit(4, "tables");
    a.mem(Mem::LDR, 3, 4, reg(0, LSL, 2));
    a.mov(0, reg(1));
    a.mov(14, reg(15));
    a.bx(3);
    a.ldr(3, 4, 32);                                                    // the object: a number, then the callback
    a.mov(14, reg(15));
    a.bx(3);
    a.pop(0x4010);
    a.bx(14);
    a.label("tables");
    a.word_of("handlers");
    arm("method");                                                      // method(n): the n-th of a class's tiny methods, through a table of its own
    a.push(0x4000);
    a.ldr_value(1, 0x08001100);
    a.mem(Mem::LDR, 1, 1, reg(0, LSL, 3));
    a.mov(14, reg(15));
    a.bx(1);
    a.pop(0x4000);
    a.bx(14);
    a.pool();

    // ---- the handlers. Only the table has their addresses
    arm("doubles");                                                     // with a frame
    a.push(0x4010);
    a.mov(4, reg(0));
    a.add(0, 0, reg(4));
    a.pop(0x4010);
    a.bx(14);
    a.label("triples");                                                 // Thumb, with a frame
    a.t_push(0x10, true);
    a.t_add3i(4, 0, 0);
    a.t_add3(0, 0, 0);
    a.t_add3(0, 0, 4);
    a.t_pop(0x10, false);
    a.t_pop(0x02, false);
    a.t_bx(1);
    a.align(4);
    arm("squares");                                                     // without one
    a.mul(1, 0, 0);
    a.mov(0, reg(1));
    a.bx(14);
    arm("callback");
    a.push(0x4000);
    a.bl("adds_one");
    a.pop(0x4000);
    a.bx(14);
    arm("adds_one");
    a.add(0, 0, imm(1));
    a.bx(14);
    for (int n = 0; n < 4; ++n) {                                       // methods of a class: return a constant. One is empty
        arm("method" + std::to_string(n));
        if (n != 2) a.mov(0, imm(uint32_t(100 + n)));
        a.bx(14);
    }

    // ---- data
    while (a.here() < 0x08001000) a.word(0);
    a.label("handlers");
    a.word_of("doubles");
    a.word_of("triples", 1);
    a.word_of("squares");
    a.word_of("doubles");
    a.word(0);
    a.word_of("text");                                                  // pointers to data: a string and numbers
    a.word_of("numbers");
    a.word_of("text", 1);                                               // and an odd one, which Thumb code would have
    a.word_of("callback");                                              // 32
    a.word(0x08001041);                                                 // into the numbers
    while (a.here() < 0x08001100) a.word(0x01020304);
    a.label("methods");                                                 // pointers to methods with an adjustment each, as C++ has them
    for (int n = 0; n < 4; ++n) { a.word_of("method" + std::to_string(n)); a.word(uint32_t(n)); }
    a.label("text");
    const std::string text = "The quick brown fox jumps over the lazy dog, and never decodes";
    for (size_t n = 0; n < 64; n += 2) a.half(uint32_t(n < text.size() ? uint8_t(text[n]) : 0) | uint32_t(n + 1 < text.size() ? uint8_t(text[n + 1]) : 0) << 8);
    a.label("numbers");
    for (int n = 0; n < 64; ++n) a.word(uint32_t(n) * 0x01010101u);

    Pointers p;
    p.program.name = isa == Isa::V4T ? "pointers4" : "pointers5";
    p.program.isa = isa;
    nue::legacy::arm::Segment s;
    s.name = "code";
    s.address = 0x08000000;
    s.execute = true;
    s.bytes = a.finish();
    s.size = s.bytes.size();
    p.program.segments.push_back(std::move(s));
    for (const char* f : {"main", "method", "doubles", "squares", "callback", "adds_one", "method0", "method1", "method2", "method3", "text", "numbers", "handlers", "methods"}) p.at[f] = a.address(f);
    p.at["triples"] = a.address("triples") + 1;
    for (const char* f : {"main", "method"}) p.program.functions.push_back({p.at[f], 0, f, false});
    return p;
}

}  // namespace pointers_test
