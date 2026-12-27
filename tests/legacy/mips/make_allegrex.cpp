// The guest of test_allegrex: the whole-number instructions that only the PSP has, each as a function: `int f(int a, int b)`, or for bit fields one function for each field of allegrex_fields.hpp.
#include "allegrex_fields.hpp"
#include "mips/asm/allegrex.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    const auto function = [&](const std::string& name, const auto& instruction) {
        a.function(name);
        a.move(v0, a1);                                                                   // what ins keeps of its destination
        instruction();
        a.jr(ra);
        a.nop();
    };
    for (const allegrex_guest::Field& f : allegrex_guest::kFields) {
        function("ext" + f.name(), [&] { allegrex::ext(a, v0, a0, f.lsb, f.size); });
        if (f.lsb + f.size <= 32) function("ins" + f.name(), [&] { allegrex::ins(a, v0, a0, f.lsb, f.size); });
    }
    function("ins_backwards", [&] { allegrex::ins_to(a, v0, a0, 12, 5); });
    for (unsigned by = 0; by < 32; ++by) {
        function("rotr_" + std::to_string(by), [&] { allegrex::rotr(a, v0, a0, by); });
        function("srl_" + std::to_string(by), [&] { a.srl(v0, a0, by); });
    }
    function("rotrv", [&] { allegrex::rotrv(a, v0, a0, a1); });
    function("srlv", [&] { a.srlv(v0, a0, a1); });
    function("seb", [&] { allegrex::seb(a, v0, a0); });
    function("seh", [&] { allegrex::seh(a, v0, a0); });
    function("wsbh", [&] { allegrex::wsbh(a, v0, a0); });
    function("wsbw", [&] { allegrex::wsbw(a, v0, a0); });
    function("bitrev", [&] { allegrex::bitrev(a, v0, a0); });
    function("clz", [&] { allegrex::clz(a, v0, a0); });
    function("clo", [&] { allegrex::clo(a, v0, a0); });
    function("max", [&] { allegrex::max(a, v0, a0, a1); });
    function("min", [&] { allegrex::min(a, v0, a0, a1); });
    function("max_with_zero", [&] { allegrex::max(a, v0, a0, zero); });

    // int accumulate(int* hi_lo, int a, int b, int which): hi and lo from the block, one of the four, back into the block
    using Product = void (*)(Assembler&, Reg, Reg);
    const struct { const char* name; Product append; } products[] = {{"madd", allegrex::madd}, {"maddu", allegrex::maddu}, {"msub", allegrex::msub}, {"msubu", allegrex::msubu}};
    for (const auto& p : products) {
        a.function(p.name);
        a.lw(t0, 0, a0);
        a.lw(t1, 4, a0);
        a.mthi(t0);
        a.mtlo(t1);
        p.append(a, a1, a2);
        a.mfhi(t0);
        a.mflo(t1);
        a.sw(t0, 0, a0);
        a.jr(ra);
        a.sw(t1, 4, a0);
    }
    // Results that go nowhere: the instructions with $0 as destination leave it at 0
    a.function("to_zero");
    allegrex::ext(a, zero, a0, 0, 32);
    allegrex::ins(a, zero, a0, 0, 32);
    allegrex::rotr(a, zero, a0, 1);
    allegrex::bitrev(a, zero, a0);
    allegrex::clz(a, zero, a0);
    allegrex::max(a, zero, a0, a1);
    a.jr(ra);
    a.addu(v0, zero, zero);
    return write_guest(argv[1], "allegrex", a.program(Profile::allegrex, "allegrex"), "prefix = \"psp32_\"");
}
