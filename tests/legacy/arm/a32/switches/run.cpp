#include "a32/switches/code.hpp"
#include "a32/switches/machine.hpp"
#include "switches4.h"
#include "switches5.h"

using namespace switch_test;

static void run(Isa isa, const nue::legacy::arm::A32Module& module) {
    const Switches s = switches(isa);
    guest_test::Machine m(s.program, module);
    for (const Form& f : s.forms) {
        const int before = nue_test::failures();
        for (uint32_t k = 0; k < f.answers.size(); ++k) {
            const uint32_t answer = m.call(f.key, {f.low + k});
            CHECK_EQ(m.stopped.has_value(), f.answers[k] == 0xFFFFFFFF);
            if (f.answers[k] != 0xFFFFFFFF) CHECK_EQ(answer, f.answers[k]);
            else if (m.stopped) CHECK(m.stopped->why == nue::legacy::arm::A32Stop::SwitchMiss && m.stopped->address == f.jump);
        }
        for (const uint32_t number : {f.low - 1, f.low + uint32_t(f.answers.size()), 1000u, 0xFFFFFFFFu}) {
            if (number - f.low < f.answers.size()) continue;            // -1 has a case in one of them
            if (f.outside == Outside::HasCase || (f.outside == Outside::Stops && number != f.low + f.answers.size())) continue;
            const uint32_t answer = m.call(f.key, {number});
            CHECK_EQ(m.stopped.has_value(), f.outside == Outside::Stops);
            if (f.outside == Outside::Gives99) CHECK_EQ(answer, 99u);
            else if (m.stopped) CHECK(m.stopped->why == nue::legacy::arm::A32Stop::SwitchMiss && m.stopped->address == f.jump);
        }
        if (nue_test::failures() != before) std::printf("  ... in %s\n", f.name.c_str());
    }
}

int main(int argc, char**) {
    if (argc < 2) return 2;
    std::printf("ARMv4T\n");
    run(Isa::V4T, switches4_module);
    std::printf("ARMv5TE\n");
    run(Isa::V5TE, switches5_module);
    CHECK(nue_test::checks() > 500);                                    // the forms were there
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
