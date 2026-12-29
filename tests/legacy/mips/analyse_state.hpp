// What the analysis believes about a register after one instruction (src/legacy/mips/analyse/state.hpp), where a whole program would hardly show it.
#pragma once

#include "analyse/state.hpp"
#include "analyse_support.hpp"

namespace nue::legacy::mips::test {

// sc and scd leave in rt whether they stored. An address that was in it is gone: a jump through rt after them goes who knows where, not there.
TEST_CASE(address_before_a_store_conditional) {
    const Config config = {};
    for (const Profile profile : {Profile::vr4300, Profile::allegrex}) {
        Assembler a(0x80010000, big_endian(profile));
        a.function("main");
        a.jr(ra);
        a.nop();
        const Program p = a.program(profile, "conditional");
        const analyser::Image image(p, config);
        for (const uint32_t word : {0xE0880000u, 0xF0880000u}) {                          // sc t0, 0(a0); scd t0, 0(a0)
            const Instruction store = decode(profile, 0x80010008, word);
            if (profile == Profile::allegrex && store.op() == 0x3C) continue;             // the vector unit's there
            CHECK(store.valid);
            analyser::Tracker tracker(image);
            analyser::State s = tracker.entry();
            tracker.step(s, decode(profile, 0x80010000, 0x3C088001));                     // lui t0, 0x8001
            tracker.step(s, decode(profile, 0x80010004, 0x25080040));                     // addiu t0, t0, 0x40
            CHECK(s.r[8].kind == analyser::Value::constant && s.r[8].add == 0x80010040);
            tracker.step(s, store);
            CHECK(s.r[8].kind == analyser::Value::unknown && s.r[8].root >= 32);          // no register's value at the entry either
            CHECK(s.r[4].kind == analyser::Value::unknown && s.r[4].root == 4);           // a0 is what it was
        }
    }
}

}  // namespace nue::legacy::mips::test
