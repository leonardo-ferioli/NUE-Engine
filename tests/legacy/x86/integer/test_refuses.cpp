// What the tool leaves untranslated on purpose, and that it says why.
#include "legacy/x86/asm.hpp"
#include "nue_test.h"
#include "recomp/emitter.hpp"

using namespace x86_test;
using namespace nue::legacy::x86::tool;

struct Answer { std::string problem, text; };
static Answer translated(std::initializer_list<int> bytes) {
    Asm a(0x1000);
    a.raw(bytes);
    a.ret();
    Unit u;
    u.program.name = "t";
    u.program.entry = 0x1000;
    u.program.sections.push_back({".text", a.base, uint32_t(a.out.size()), true, false, a.out});
    u.options.live_flags = false;
    u.decoder = std::make_unique<Decoder>(u.program);
    find_functions(u);
    Answer out;
    out.text = translate(u, u.functions.at(0x1000));
    for (const std::string& p : u.problems) out.problem += p + "\n";
    return out;
}
static bool names(const Answer& a, const char* what) { return a.problem.find("00001000: not translated: ") == 0 && a.problem.find(what) != std::string::npos && a.text.find("X86_TRAP(0x1000u") != std::string::npos; }

TEST_CASE(newer) {
    CHECK(names(translated({0x66, 0x0F, 0x6F, 0xC1}), "SSE2"));                  // movdqa xmm0, xmm1
    CHECK(names(translated({0x0F, 0xC3, 0x01}), "SSE2"));                        // movnti [ecx], eax
    CHECK(names(translated({0xDB, 0x08}), "SSE3"));                              // fisttp
    CHECK(names(translated({0x0F, 0xC7, 0xF0}), "RDRAND"));
}
TEST_CASE(not_here) {
    CHECK(names(translated({0x0F, 0x02, 0xC1}), "lar"));                         // no descriptor tables
    CHECK(names(translated({0xCF}), "iretd"));
    CHECK(names(translated({0x9A, 0, 0, 0, 0, 8, 0}), "call"));                  // far
    CHECK(names(translated({0x66, 0xC3}), "ret"));                               // a return to 16 bits of address
}
TEST_CASE(knows) {
    const Answer a = translated({0xF3, 0xA6});                                   // repe cmpsb
    CHECK(a.problem.empty());
    CHECK(a.text.find("x86_rep_cmps<0x8D5u, uint8_t, true, 32>(f, ctx, base, 0u);") != std::string::npos);
    const Answer b = translated({0xD3, 0xE0});
    CHECK(b.problem.empty() && b.text.find("ctx.eax.u32 = x86_shl<0x8D5u, uint32_t>(f, ctx.eax.u32, ctx.ecx.l);") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(newer);
    RUN(not_here);
    RUN(knows);
TEST_MAIN_END
