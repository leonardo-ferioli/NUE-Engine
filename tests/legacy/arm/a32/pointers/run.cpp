#include "a32/pointers/code.hpp"
#include "a32/switches/machine.hpp"
#include "pointers4.h"
#include "pointers5.h"

using namespace pointers_test;

static void run(Isa isa, const nue::legacy::arm::A32Module& module) {
    const Pointers p = pointers(isa);
    guest_test::Machine m(p.program, module);
    const uint32_t main = p.at.at("main"), method = p.at.at("method");
    CHECK_EQ(m.call(main, {0, 5}), 11u);                                // 2 x + 1
    CHECK_EQ(m.call(main, {1, 5}), 16u);
    CHECK_EQ(m.call(main, {2, 5}), 26u);
    CHECK_EQ(m.call(main, {3, 7}), 15u);
    CHECK(!m.stopped);
    CHECK_EQ(m.call(method, {0}), 100u);
    CHECK_EQ(m.call(method, {1}), 101u);
    CHECK_EQ(m.call(method, {2}), 2u);                                  // the empty one
    CHECK_EQ(m.call(method, {3}), 103u);
    CHECK(!m.stopped);
    if (m.stopped) std::printf("  stopped at %08X\n", m.stopped->address);
}

int main(int argc, char**) {
    if (argc < 2) return 2;
    std::printf("ARMv4T\n");
    run(Isa::V4T, pointers4_module);
    std::printf("ARMv5TE\n");
    run(Isa::V5TE, pointers5_module);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
