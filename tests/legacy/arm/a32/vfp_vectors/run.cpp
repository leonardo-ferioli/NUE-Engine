// vadd.f32 and vsub.f32 as an ARM11 answered them: 58 x 58 operands in four rounding modes, with flush to zero and default NaN (make.py says where the rows come from). vfp.h has to
// give every result and the three flags that it keeps. The model that the other tests ask has to give all of FPSCR, or it would be worth nothing.
#include "a32/vfp/inputs.hpp"
#include "nue_legacy/arm/a32/vfp.h"
#include "nue_test.h"

#include <fstream>
#include <iterator>

using namespace nue::legacy::arm;
using namespace vfp_test;

namespace {

std::vector<uint8_t> g_file;
uint32_t word_at(size_t byte) { return uint32_t(g_file[byte] | g_file[byte + 1] << 8 | g_file[byte + 2] << 16) | uint32_t(g_file[byte + 3]) << 24; }

}  // namespace

TEST_CASE(what_a_console_answered) {
    CHECK(g_file.size() > 16 && word_at(0) == 0x31504656);
    if (nue_test::failures()) return;
    const uint32_t mode_count = word_at(4), count = word_at(8), operations = word_at(12), cases = mode_count * count * count;
    CHECK(mode_count == 4 && count == 58 && operations == 2 && g_file.size() == 16 + 4 * (mode_count + count) + size_t(operations) * cases * 5);
    if (nue_test::failures()) return;
    std::vector<uint32_t> mode, operand;
    for (uint32_t k = 0; k < mode_count; ++k) mode.push_back(word_at(16 + 4 * k));
    for (uint32_t k = 0; k < count; ++k) operand.push_back(word_at(16 + 4 * (mode_count + k)));

    A32Core core;
    Complaints ours[2] = {{"vadd"}, {"vsub"}}, model[2] = {{"vadd of the model"}, {"vsub of the model"}};
    size_t at = 16 + 4 * (mode_count + count);
    for (uint32_t op = 0; op < operations; ++op) {
        const size_t flags = at + 4 * size_t(cases);
        for (uint32_t k = 0; k < cases; ++k) {
            const uint32_t before = mode[k / (count * count)], n = operand[k / count % count], m = operand[k % count], result = word_at(at + 4 * size_t(k)), after = g_file[flags + k];
            uint32_t fpscr = before, got;
            {
                const Mode host(core.c, before);
                got = uint32_t(word<float>(op ? a32_vsub(number<float>(n), number<float>(m), fpscr) : a32_vadd(number<float>(n), number<float>(m), fpscr)));
            }
            if (got != result || fpscr != (before | (after & kKept))) ours[op](before, 0, n, m, got, fpscr & 0xFF, result, after & kKept);
            Vfp console(before);
            const uint64_t said = op ? console.sub(kSingle, n, m) : console.add(kSingle, n, m);
            if (said != result || console.fpscr != (before | after)) model[op](before, 0, n, m, said, console.fpscr & 0xFF, result, after);
        }
        at = flags + cases;
        CHECK_EQ(ours[op].count, 0);
        CHECK_EQ(model[op].count, 0);
    }
    std::printf("%u rows\n", operations * cases);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::ifstream in(argv[1], std::ios::binary);
    g_file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    what_a_console_answered();
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
