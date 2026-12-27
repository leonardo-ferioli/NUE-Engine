#include "a32/returns/code.hpp"
#include "a32/switches/machine.hpp"
#include "returns4.h"
#include "returns5.h"

using namespace returns_test;

static void run(Isa isa, const nue::legacy::arm::A32Module& module) {
    const Returns r = returns(isa);
    guest_test::Machine m(r.program, module);
    const uint32_t room = 0x03000100;                                   // for the buffers
    const auto good = [&](const char* name, std::initializer_list<uint32_t> arguments, uint32_t expected) {
        const uint32_t answer = m.call(r.at.at(name), arguments);
        if (m.stopped) std::printf("  %s stopped at %08X: %s\n", name, m.stopped->address, nue::legacy::arm::a32_stop_name(m.stopped->why));
        CHECK(!m.stopped);
        if (answer != expected) std::printf("  ... %s\n", name);
        CHECK_EQ(answer, expected);
    };
    for (const uint32_t depth : {0u, 1u, 5u, 300u}) {
        good("tries", {room, depth}, 107);
        good("t_tries", {room, depth}, 207);
    }
    good("outer", {3}, 1004);
    good("outer", {20}, 21);
    good("add_three", {1}, 4);
    good("add_two", {1}, 3);
    good("long_loop", {3}, 3 * 170);
    good("with_ten", {3}, 10 + 3 * 100 + 2 * 70);
    good("here", {room}, 5 + 6 + 7);
    good("here", {room}, 5 + 6 + 7);
}

int main(int argc, char**) {
    if (argc < 2) return 2;
    std::printf("ARMv4T\n");
    run(Isa::V4T, returns4_module);
    std::printf("ARMv5TE\n");
    run(Isa::V5TE, returns5_module);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
