// What registers in local variables are worth to 64-bit code: long loops with the registers in the context and in locals. A short run has its answer checked; the time of a long
// one is printed and nothing more. It is nearly all that the program does, so that the time ctest shows for a case says the same.
//
//   run <folder> integer_context | integer_locals | float_context | float_locals | vector_context | vector_locals
#include "a64/switches/machine.hpp"
#include "loops.h"
#include "loops_locals.h"
#include "nue_test.h"

#include <chrono>
#include <cstring>
#include <string>

using namespace nue::legacy::arm;

static uint64_t integer(const uint64_t* words, uint64_t passes) {
    uint64_t mixed = 0, sum = 0;
    for (uint64_t p = 0; p < passes; ++p) for (uint32_t i = 0; i < 256; ++i) {
        mixed ^= words[i];
        mixed += mixed << 5;
        mixed ^= mixed >> 7;
        sum += mixed;
    }
    return mixed + sum;
}
// The numbers go in pairs of groups of `lanes`; the answer has the bits of the first two lanes, or of the only one.
static uint64_t floats(const float* list, uint64_t passes, uint32_t lanes) {
    float products[4] = {}, thirds[4] = {};
    for (uint64_t p = 0; p < passes; ++p) for (uint32_t i = 0; i < 256; i += 2 * lanes) for (uint32_t k = 0; k < lanes; ++k) {
        const float product = list[i + k] * list[i + k + lanes];
        products[k] += product;
        thirds[k] += product * list[i + k];
    }
    const float all[2] = {products[0] + thirds[0], lanes > 1 ? products[1] + thirds[1] : 0.0f};
    uint64_t bits;
    std::memcpy(&bits, all, 8);
    return bits;
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string what = argv[2];
    const bool kept = what.ends_with("_locals"), one = what.starts_with("float_"), four = what.starts_with("vector_");
    const A64Module& module = kept ? loops_locals_module : loops_module;
    Program program;
    std::string error;
    const bool read = load(std::filesystem::path(argv[1]) / module.name, program, &error);
    CHECK(read);
    if (!read) return std::printf("%s\n", error.c_str()), 1;
    a64_test::Machine m(program, module);
    alignas(16) uint64_t words[256];
    alignas(16) float list[256];
    for (uint32_t i = 0; i < 256; ++i) { words[i] = i * 0x9E3779B97F4A7C15ull; list[i] = float(i % 31) * 0.125f - 1.5f; }
    uint64_t at = 0;
    for (const Function& f : program.functions) if (f.name == (four ? "vectors" : one ? "floats" : "integer")) at = f.address;

    const uint64_t passes = four ? 1000000 : 300000;
    const uint64_t data = uint64_t(reinterpret_cast<uintptr_t>(one || four ? static_cast<const void*>(list) : static_cast<const void*>(words)));
    CHECK_EQ(m.call(at, data, uint64_t(100)), one || four ? floats(list, 100, four ? 4 : 1) : integer(words, 100));
    const auto from = std::chrono::steady_clock::now();
    const uint64_t answer = m.call(at, data, passes);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    CHECK(!m.stopped);
    const double instructions = double(passes) * (four ? 32 * 8 : one ? 128 * 9 : 256 * 7);
    std::printf("%s: %.3f s, %.3f ns for each of %.0f million instructions (%016llX)\n", what.c_str(), seconds, seconds * 1e9 / instructions, instructions / 1e6, (unsigned long long)answer);
    return nue_test::failures() ? 1 : 0;
}
