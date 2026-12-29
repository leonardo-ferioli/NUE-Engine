// The table of functions: the program's, the host's in their place; rfi as a jump.
#pragma once
#include "machine/fakes.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

namespace nue::legacy::dol::test {

struct Fatal { std::string text; };
template <class F> std::string fatal_text(F&& run) {            // what the program would have ended with
    ppc::set_fatal_handler([](const char* text) { throw Fatal{text}; });
    std::string text;
    try { run(); } catch (const Fatal& f) { text = f.text; }
    ppc::set_fatal_handler(nullptr);
    return text;
}

inline void own_a(ppc::PPCContext750& ctx, uint8_t*) { ctx.r3.u64 = 0xA; }
inline void own_b(ppc::PPCContext750& ctx, uint8_t*) { ctx.r3.u64 = 0xB; }
inline void hosts(ppc::PPCContext750& ctx, uint8_t*) { ctx.r3.u64 = 0x40; }
inline ppc::PPCModule small_module() {
    static const ppc::PPCFuncMapping functions[] = {{0x80003100, ppc::kPpcAbsolute, ppc::ppc_any<ppc::PPCContext750>(&own_a)},
                                                    {0x80003200, ppc::kPpcAbsolute, ppc::ppc_any<ppc::PPCContext750>(&own_b)}};
    return {ppc::kPpcCodeVersion, ppc::Cpu::Gekko, "small", 0, functions, 2, nullptr, 0};
}

TEST_CASE(functions_and_replacements) {
    const auto guest = make_guest();
    Guest& g = *guest;
    const ppc::PPCModule module = small_module();
    const auto call = [&](uint32_t address) { return ppc::call750<uint32_t>(g.context(), g.base(), address); };
    CHECK(fatal_text([&] { call(0x80003100); }).find("80003100") != std::string::npos);
    g.replace(0x80003200, &hosts);                              // before the program is there, or after: it stays
    g.add_module(module);
    CHECK(call(0x80003100) == 0xA && call(0x80003200) == 0x40);
    g.replace(0x80003100, &hosts);
    g.replace(0x80003200, nullptr);
    CHECK(call(0x80003100) == 0x40 && call(0x80003200) == 0xB);
    g.replace(0x80003100, nullptr);
    CHECK_EQ(call(0x80003100), 0xAu);
    g.replace(0x80003300, &hosts);
    g.replace(0x80003302, &hosts);                              // no address of a function: refused
    CHECK_EQ(call(0x80003300), 0x40u);
    g.replace(0x80003300, nullptr);
    CHECK(!fatal_text([&] { call(0x80003300); }).empty());

    ppc::PPCModule other = module;
    other.version = 99;
    CHECK(!fatal_text([&] { g.add_module(other); }).empty());
    other = module;
    other.cpu = ppc::Cpu::Cell;
    CHECK(!fatal_text([&] { g.add_module(other); }).empty());
    uint32_t bases[1] = {};
    other = module;
    other.section_bases = bases;
    CHECK(!fatal_text([&] { g.add_module(other); }).empty());
}

TEST_CASE(jumps_with_rfi) {
    const auto guest = make_guest();
    Guest& g = *guest;
    ppc::PPCContext750& c = g.context();
    const ppc::PPCModule module = small_module();
    g.add_module(module);
    const auto rfi = [&](uint32_t to, uint32_t msr) { c.srr0 = to; c.srr1 = msr; c.hooks->rfi(c, g.base()); };
    c.lr = 0x80001000;
    c.r3.u64 = 1;
    rfi(0x80001000, 0xF0009032);                                // to the caller: the generated code returns
    CHECK(c.r3.u32 == 1 && c.msr == 0x80009032);                // only the bits that rfi brings
    rfi(0x00003200, 0x1002);                                    // to a function by its physical address, translation off
    CHECK(c.r3.u32 == 0xB && c.msr == 0x1002);
    CHECK(fatal_text([&] { rfi(0x80004444, 0x1032); }).find("80004444") != std::string::npos);
}

}  // namespace nue::legacy::dol::test
