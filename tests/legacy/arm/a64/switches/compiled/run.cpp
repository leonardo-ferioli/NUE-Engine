// What a real compiler makes of program.cpp, recompiled, and run beside the same source compiled for this machine.
#include "a64/switches/compiled/elf.hpp"
#include "a64/switches/machine.hpp"
#include "compiled64_headers.h"
#include "compiled64_names.h"
#include "nue_test.h"

#include <stddef.h>
#include <stdint.h>

namespace host {
#include "a64/switches/compiled/program.cpp"
}

static void run(const char* name, const nue::legacy::arm::A64Module& module) {
    std::printf("%s\n", name);
    a64_test::Compiled c;
    std::string error;
    const bool read = a64_test::read_elf(std::string(COMPILED_FOLDER "/") + name + ".elf", c, &error);
    CHECK(read);
    if (!read) return void(std::printf("  %s\n", error.c_str()));
    a64_test::Machine m(c.program, module);
    host::g_trace = host::g_count = 0;                                  // both start from nothing
    host::g_callback = nullptr;
    host::g_shape.size = 3;
    host::g_square.size = 5;
    host::g_star.size = 7;
    uint32_t seed = 1;
    int bad = 0;
    for (int round = 0; round < 60 && bad < 5; ++round) for (uint32_t which = 0; which < host::kTests; ++which) {
        seed = seed * 1664525 + 1013904223;
        const uint32_t a = round < 32 ? uint32_t(round) : seed >> 7, b = round < 16 ? seed >> 28 : seed * 7;
        const uint32_t expected = host::run(which, a, b), answer = uint32_t(m.call(c.program.entry, which, a, b));
        if (m.stopped) std::printf("  test %u of round %d stopped at %llX: %s\n", which, round, static_cast<unsigned long long>(m.stopped->address - m.base), nue::legacy::arm::a64_stop_name(m.stopped->why));
        else if (answer != expected) std::printf("  test %u of round %d: %08X, and here %08X\n", which, round, answer, expected);
        const bool good = !m.stopped && answer == expected;
        CHECK(good);
        if (!good && ++bad == 5) break;
    }
}

int main(int argc, char**) {
    if (argc < 2) return 2;
#define ONE(name) run(#name, name##_module);
    COMPILED_EACH(ONE)
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
