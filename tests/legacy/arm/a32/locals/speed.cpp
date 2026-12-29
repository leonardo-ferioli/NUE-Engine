// What registers in local variables are worth to 32-bit code: long loops with the registers in the context and in locals. A short run has its answer checked; the time of a long
// one is printed and nothing more. It is nearly all that the program does, so that the time ctest shows for a case says the same.
//
//   run <folder> integer_context | integer_locals | flat_context | flat_locals | float_context | float_locals
#include "a32/switches/machine.hpp"
#include "flat.h"
#include "flat_locals.h"
#include "pages.h"
#include "pages_locals.h"

#include <chrono>
#include <cstring>
#include <string>

using guest_test::Machine;
using namespace nue::legacy::arm;

static constexpr uint32_t kList = 0x03000400, kPasses = 300000, kChecked = 100;

static uint32_t integer(const uint32_t* words, uint32_t passes) {
    uint32_t mixed = 0, sum = 0;
    for (uint32_t p = 0; p < passes; ++p) for (uint32_t i = 0; i < 256; ++i) {
        mixed ^= words[i];
        mixed += mixed << 5;
        mixed ^= mixed >> 7;
        sum += mixed;
    }
    return mixed + sum;
}
static uint32_t floats(const float* list, uint32_t passes) {
    float products = 0, thirds = 0;
    for (uint32_t p = 0; p < passes; ++p) for (uint32_t i = 0; i < 256; i += 2) {
        const float product = list[i] * list[i + 1];
        products += product;
        thirds += product * list[i];
    }
    const float all = products + thirds;
    uint32_t bits;
    std::memcpy(&bits, &all, 4);
    return bits;
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string what = argv[2];
    const bool kept = what.ends_with("_locals"), flat = !what.starts_with("integer_"), with_floats = what.starts_with("float_");
    const A32Module& module = flat ? kept ? flat_locals_module : flat_module : kept ? pages_locals_module : pages_module;
    Program program;
    std::string error;
    const bool read = load(std::filesystem::path(argv[1]) / module.name, program, &error);
    CHECK(read);
    if (!read) return std::printf("%s\n", error.c_str()), 1;
    Machine m(program, module);
    uint32_t words[256];
    float list[256];
    for (uint32_t i = 0; i < 256; ++i) { words[i] = i * 0x9E3779B9u; list[i] = float(i % 31) * 0.125f - 1.5f; }
    std::memcpy(flat ? m.flat->base() + kList : m.ram.data() + (kList & (kA32PageBytes - 1)), with_floats ? static_cast<const void*>(list) : static_cast<const void*>(words), 1024);
    uint32_t key = 0;
    for (const Function& f : program.functions) if (f.name == (with_floats ? "floats" : "integer")) key = uint32_t(f.address);

    CHECK_EQ(m.call(key, {kList, kChecked}), with_floats ? floats(list, kChecked) : integer(words, kChecked));
    const auto from = std::chrono::steady_clock::now();
    const uint32_t answer = m.call(key, {kList, kPasses});
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    CHECK(!m.stopped);
    const double instructions = double(kPasses) * (with_floats ? 128 * 9 : 256 * 7);
    std::printf("%s: %.3f s, %.3f ns for each of %.0f million instructions (%08X)\n", what.c_str(), seconds, seconds * 1e9 / instructions, instructions / 1e6, answer);
    return nue_test::failures() ? 1 : 0;
}
