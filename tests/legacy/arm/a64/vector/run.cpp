// The recompiled guest against the model, word by word, and the functions of hand.cpp.
#include "a64/vector/run.hpp"
#include "a64/float/guest.hpp"
#include "nue_legacy/arm/a64/simd.h"

using namespace vector_test;
using namespace nue::legacy::arm;

static void recompiled(const std::filesystem::path& folder, bool numbers_only) {
    static float_test::Guest g(folder);
    A64Context& c = g.c;
    alignas(16) uint8_t memory[sizeof(State::memory)];
    const uint64_t here = uint64_t(reinterpret_cast<uintptr_t>(memory));
    uint32_t looked_up = 0;
    A64Function code = nullptr;
    const auto mode = [&](uint64_t fpcr) { a64_set_fpcr(c, fpcr); };
    // Without A64_FLOAT_STATUS the flags of floating point stay as they were. QC is kept either way.
    const Tally t = hold_against_model(numbers_only, A64_FLOAT_STATUS ? ~uint64_t(0) : kSaturated, mode, [&](uint32_t address, State& s) {
        if (address != looked_up) looked_up = address, code = g.code.find(g.base + address);
        if (!code) { s.fpcr = ~uint64_t(0); return; }
        for (int k = 0; k < 8; ++k) c.v[k == 7 ? 31 : k] = s.v[k];
        for (int k = 0; k < 4; ++k) c.x[k] = s.x[k];
        c.x[2] += here;
        c.fpsr = s.fpsr;
        std::memcpy(memory, s.memory, sizeof memory);
        code(c);
        for (int k = 0; k < 8; ++k) s.v[k] = c.v[k == 7 ? 31 : k];
        for (int k = 0; k < 4; ++k) s.x[k] = c.x[k];
        s.x[2] -= here;
        s.fpsr = c.fpsr;
        std::memcpy(s.memory, memory, sizeof memory);
    });
    CHECK_EQ(t.wrong, 0u);
    CHECK_EQ(t.functions + (numbers_only ? 0 : words().without_row.size()), numbers_only ? 386u : 3368u);         // counted with Capstone's tables, as those of test_a64_simd_forms.cpp
    if (!words().without_row.empty()) std::printf("%zu forms are in no function: the table of instructions has no row for them. test_a64_simd_forms.cpp asks for them\n", words().without_row.size());
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string name = argv[2];
    try {
        if (name == "integers") recompiled(argv[1], false);
        else if (name == "numbers") recompiled(argv[1], true);
        else if (name == "native") CHECK(on_this_processor(false) && on_this_processor(true));
        else hand_written(argv[1]);
    } catch (const std::exception& e) { return std::printf("%s\n", e.what()), 1; }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
