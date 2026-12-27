// Runs VFPv2 through the whole tool. instructions: each one of cases.inc as recompiled code, against what its text means to the exact model, in every mode of FPSCR and as short
// vectors, with everything else unchanged. functions: what a program of the console does with them: matrices, a vector of length 1, comparisons and conditions, blocks, literals.
#include "a32/vfp/inputs.hpp"
#include "a32/vfp/line.hpp"
#include "arm11vfp.h"

#include "nue_legacy/guest_memory.hpp"
#include "nue_test.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <memory>

using namespace nue::legacy;
using namespace nue::legacy::arm;
using namespace vfp_test;

namespace {

constexpr uint32_t kData = 0x00200000, kStack = kData + 0x8000, kHome = kA32HostKey, kFast = kFlush | kDefaultNan;

struct Machine {
    Program program;
    A32Code code;
    A32Core core;
    A32Context& c = core.c;
    std::unique_ptr<ArenaMemory> arena;
    uint8_t* base = nullptr;

    bool open(const std::filesystem::path& folder) {
        std::string error;
        CHECK(load(folder / "arm11vfp", program, &error));
        CHECK_EQ(arm11vfp_module.code_hash, code_hash(program));
        code.attach(arm11vfp_module);
        ArenaConfig config;
        config.arena_size = 0x40000000;
        config.alloc_begin = 0x20000000;
        config.alloc_end = 0x30000000;
        arena = ArenaMemory::create(config);
        CHECK(arena && arena->commit(kData, 0x10000, kPageReadWrite) == NUE_OK);
        if (!arena) return false;
        base = arena->base();
        c.code = &code;
        c.r[13] = kStack;
        c.r[14] = kHome;
        return true;
    }
    uint32_t key(const std::string& name) const {
        for (const nue::legacy::arm::Function& f : program.functions) if (f.name == name) return uint32_t(f.address);
        std::printf("  no function %s\n", name.c_str());
        CHECK(false);
        return 0;
    }
    bool run(uint32_t at) { return a32_run(c, base, at, kHome) && c.depth == 0 && !c.leaving; }
    uint32_t call(const char* name, std::initializer_list<uint32_t> arguments = {}) { return a32_call(c, base, key(name), arguments); }
    template <class T> T at(uint32_t address) { T v; std::memcpy(&v, base + address, sizeof v); return v; }
    template <class T> void put(uint32_t address, T v) { std::memcpy(base + address, &v, sizeof v); }
};

void show(const char* what, const State& s) {
    std::printf("    %s FPSCR %08x flags %u%u%u%u\n", what, s.fpscr, s.n, s.z, s.c, s.v);
    for (int k = 0; k < 32; k += 8) std::printf("      s%-2d %08x %08x %08x %08x %08x %08x %08x %08x\n", k, s.s[k], s.s[k + 1], s.s[k + 2], s.s[k + 3], s.s[k + 4], s.s[k + 5], s.s[k + 6], s.s[k + 7]);
}

void instructions(Machine& m) {
    A32Context& c = m.c;
    Random random(0x2545F4914F6CDD1Dull);
    const std::vector<uint64_t> singles = edges(kSingle), doubles = edges(kDouble);
    std::vector<uint32_t> statuses;
    for (const uint32_t mode : modes()) for (const uint32_t vectors : {0u, 3u << 16, 1u << 16, 2u << 16 | 3u << 20, 7u << 16}) statuses.push_back(mode | vectors);         // LEN 1, 4, 2, 3 with STRIDE 2, 8
    const auto pick = [&](const std::vector<uint64_t>& from, Format f) {
        const uint64_t edge = from[random.below(uint32_t(from.size()))];
        return random.below(2) ? edge : random_near(f, edge, random);
    };
    size_t asked = 0;
    for (size_t n = 0; n < std::size(kCases); ++n) {
        const Line line(kCases[n].text);
        const uint32_t key = m.key("case_" + std::to_string(n));
        int bad = 0;
        for (const uint32_t status : statuses) {
            for (int k = 0; k < 24; ++k) {
                State before;
                if (k & 1) for (uint32_t j = 0; j < 16; ++j) { const uint64_t v = pick(doubles, kDouble); before.s[2 * j] = uint32_t(v); before.s[2 * j + 1] = uint32_t(v >> 32); }
                else for (uint32_t& s : before.s) s = uint32_t(pick(singles, kSingle));
                for (uint32_t j = 0; j < 13; ++j) before.r[j] = uint32_t(random()) >> random.below(32);
                before.r[13] = kStack;
                before.r[14] = kHome;
                before.fpscr = status | (random.below(4) == 0 ? 0x50000001u : 0u);                  // the flags of an earlier comparison, and a cumulative one
                before.n = random.below(2);
                before.z = random.below(2);
                before.c = random.below(2);
                before.v = random.below(2);

                std::memcpy(c.sw, before.s, sizeof before.s);
                for (uint32_t j = 0; j < 15; ++j) c.r[j] = before.r[j];
                c.fpscr = before.fpscr;
                c.n = before.n;
                c.z = before.z;
                c.c = before.c;
                c.v = before.v;
                const bool came_back = m.run(key);

                State wanted = before;
                const bool known = line.run(wanted);
                constexpr uint32_t kNotKept = kUnderflow | kInexact | kInputTooSmall;
                if (std::strncmp(kCases[n].text, "vmsr", 4)) wanted.fpscr = (wanted.fpscr & ~kNotKept) | (before.fpscr & kNotKept);
                bool good = came_back && known && !std::memcmp(c.sw, wanted.s, sizeof wanted.s) && c.fpscr == wanted.fpscr && c.n == wanted.n && c.z == wanted.z && c.c == wanted.c && c.v == wanted.v;
                for (uint32_t j = 0; j < 15; ++j) good &= c.r[j] == wanted.r[j];
                ++asked;
                if (good || ++bad > 1) continue;
                State got;
                std::memcpy(got.s, c.sw, sizeof got.s);
                got.fpscr = c.fpscr;
                got.n = c.n;
                got.z = c.z;
                got.c = c.c;
                got.v = c.v;
                std::printf("  %s%s\n", kCases[n].text, known ? "" : ": the test does not know this text");
                show("before", before);
                show("got   ", got);
                show("wanted", wanted);
            }
        }
        if (bad) std::printf("  %s: %d differ\n", kCases[n].text, bad);
        CHECK_EQ(bad, 0);
    }
    std::printf("%zu instructions, %zu runs\n", std::size(kCases), asked);
}

// The mode of the host is the test's own again after every run, whatever the guest did.
bool host_rounds_to_the_nearest() {
    volatile float one = 1, three = 3;
    const float r = one / three;
    return std::bit_cast<uint32_t>(r) == 0x3EAAAAAB;
}

void functions(Machine& m) {
    A32Context& c = m.c;
    c.fpscr = 0x03C00000;                                                       // what a new thread has on the console: towards zero
    // ---- the status register, and constants that a compiler must not work out
    CHECK_EQ(m.call("third"), 0x3EAAAAAAu);
    CHECK_EQ(m.call("mode", {0xFFFFFFFF}), 0x03C00000u);
    CHECK_EQ(m.call("mode", {kFast}), 0xF3F79F9Fu);                             // the bits that the register has
    CHECK_EQ(c.fpscr, kFast);
    CHECK_EQ(m.call("third"), 0x3EAAAAABu);
    CHECK_EQ(m.call("mode", {kFast | kDown}), kFast);
    CHECK_EQ(m.call("third"), 0x3EAAAAAAu);
    CHECK_EQ(m.call("third_double"), 0x55555555u);
    CHECK_EQ(c.r[1], 0x3FD55555u);
    m.call("mode", {kFast | kUp});
    CHECK_EQ(m.call("third_double"), 0x55555556u);
    CHECK(host_rounds_to_the_nearest());
    CHECK_EQ(m.call("two_thirds", {kFast | kDown}), 0x3EAAAAABu);               // up, and then down in the same function
    CHECK_EQ(c.r[1], 0x3EAAAAAAu);
    m.call("mode", {kFast});

    // ---- matrices, one number after the other and with short vectors, against the same sums on the host
    constexpr uint32_t a = kData, b = kData + 0x40, out = kData + 0x80;
    Random random(99);
    for (int round = 0; round < 200; ++round) {
        float x[4][4], y[4][4], wanted[4][4];
        for (auto* const matrix : {&x, &y}) for (auto& row : *matrix) for (float& v : row) v = random.below(5) ? float(int(random.below(20001)) - 10000) / 77.0f : 0.0f;
        std::memcpy(m.base + a, x, 64);
        std::memcpy(m.base + b, y, 64);
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                float sum = x[0][j] * y[i][0];
                for (int k = 1; k < 4; ++k) { const float product = x[k][j] * y[i][k]; sum = sum + product; }
                wanted[i][j] = sum;
            }
        }
        for (const char* const name : {"multiply", "multiply_vectors"}) {
            std::memset(m.base + out, 0xCC, 72);
            for (uint32_t k = 16; k < 32; ++k) c.sw[k] = 0x01010101 * k;
            m.call(name, {out, a, b});
            if (std::memcmp(m.base + out, wanted, 64)) std::printf("  %s, round %d\n", name, round);
            CHECK(!std::memcmp(m.base + out, wanted, 64));
            CHECK_EQ(m.at<uint32_t>(out + 64), 0xCCCCCCCCu);
            CHECK_EQ(c.fpscr, kFast);                                           // LEN is gone again
            CHECK_EQ(c.r[13], kStack);
            for (uint32_t k = 16; k < 32; ++k) CHECK_EQ(c.sw[k], 0x01010101 * k);        // these belong to the caller
        }
    }

    // ---- a vector of length 1
    const auto normalise = [&](float x, float y, float z) { m.put(kData, x); m.put(kData + 4, y); m.put(kData + 8, z); m.call("normalise", {kData}); };
    normalise(3, 0, 4);
    CHECK(m.at<float>(kData) == 3 * 0.2f && m.at<float>(kData + 4) == 0 && m.at<float>(kData + 8) == 4 * 0.2f);
    normalise(-7, 11, 13);
    const double length = std::sqrt(7.0 * 7 + 11 * 11 + 13 * 13);
    CHECK_NEAR(m.at<float>(kData), -7 / length, 2e-7);
    CHECK_NEAR(m.at<float>(kData + 4), 11 / length, 2e-7);
    CHECK_NEAR(m.at<float>(kData + 8), 13 / length, 2e-7);
    normalise(0, 0, 0);                                                         // left alone: the branch behind the comparison
    CHECK(m.at<uint32_t>(kData) == 0 && m.at<uint32_t>(kData + 4) == 0 && m.at<uint32_t>(kData + 8) == 0);
    normalise(1e-20f, 0, 0);                                                    // its square is too small to be a number here
    CHECK(m.at<float>(kData) == 1e-20f);

    // ---- comparisons: which conditions hold, EQ in bit 0 to LE in bit 13
    const auto bits_of = [](bool n, bool z, bool carry, bool v) {
        const bool holds[] = {z, !z, carry, !carry, n, !n, v, !v, carry && !z, !carry || z, n == v, n != v, !z && n == v, z || n != v};
        uint32_t out = 0;
        for (uint32_t k = 0; k < 14; ++k) out |= uint32_t(holds[k]) << k;
        return out;
    };
    const uint32_t is_less = bits_of(true, false, false, false), is_equal = bits_of(false, true, true, false), is_greater = bits_of(false, false, true, false), is_nothing = bits_of(false, false, true, true);
    const auto order = [&](float x, float y) { return m.call("order", {std::bit_cast<uint32_t>(x), std::bit_cast<uint32_t>(y)}); };
    const auto order_double = [&](double x, double y) {
        const uint64_t p = std::bit_cast<uint64_t>(x), q = std::bit_cast<uint64_t>(y);
        return m.call("order_double", {uint32_t(p), uint32_t(p >> 32), uint32_t(q), uint32_t(q >> 32)});
    };
    const float nan = std::bit_cast<float>(0x7FC00000u), infinite = std::bit_cast<float>(0x7F800000u), tiny = std::bit_cast<float>(1u);
    CHECK_EQ(order(1, 2), is_less);
    CHECK_EQ(order(-1, -2), is_greater);
    CHECK_EQ(order(2, 2), is_equal);
    CHECK_EQ(order(0.0f, -0.0f), is_equal);
    CHECK_EQ(order(-infinite, infinite), is_less);
    CHECK_EQ(order(tiny, 0), is_equal);                                         // flushed to zero
    CHECK_EQ(c.fpscr & 0xFF, 0u);
    CHECK_EQ(order(nan, 1), is_nothing);
    CHECK_EQ(order(1, nan), is_nothing);
    CHECK_EQ(c.fpscr & 0xFF, 0u);                                               // vcmp says nothing about a quiet NaN,
    CHECK_EQ(order_double(1, double(nan)), is_nothing);
    CHECK_EQ(c.fpscr & 0xFF, 1u);                                               // and vcmpe that the operation is invalid
    CHECK_EQ(order_double(-3, 2), is_less);
    CHECK_EQ(order_double(3, 2), is_greater);
    CHECK_EQ(order_double(1e300, 1e300), is_equal);
    CHECK_EQ(m.call("smaller", {std::bit_cast<uint32_t>(1.0f), std::bit_cast<uint32_t>(2.0f)}), std::bit_cast<uint32_t>(1.0f));
    CHECK_EQ(m.call("smaller", {std::bit_cast<uint32_t>(3.0f), std::bit_cast<uint32_t>(2.0f)}), std::bit_cast<uint32_t>(2.0f));
    m.call("mode", {0});                                                        // without flush to zero the smallest number is one
    CHECK_EQ(order(tiny, 0), is_greater);
    m.call("mode", {kFast});

    // ---- blocks: fldmx takes a word more than it loads, and what is pushed comes back
    constexpr uint32_t from = kData, to = kData + 0x100;
    for (uint32_t k = 0; k < 12; ++k) m.put(from + 4 * k, 0xF0000000u + k);
    std::memset(m.base + to, 0xEE, 64);
    for (uint32_t k = 16; k < 22; ++k) c.sw[k] = k;
    CHECK_EQ(m.call("blocks", {from, to}), 44u);
    CHECK_EQ(c.r[1], 8u);
    for (uint32_t k = 16; k < 22; ++k) CHECK_EQ(c.sw[k], k);
    CHECK_EQ(c.r[13], kStack);
    const uint32_t wanted[] = {0xF0000000, 0xF0000001, 0xF0000004, 0xF0000005, 0xEEEEEEEE, 0xEEEEEEEE, 0xF0000006, 0xF0000007, 0xF0000009, 0xF0000008, 0xEEEEEEEE};
    for (uint32_t k = 0; k < std::size(wanted); ++k) CHECK_EQ(m.at<uint32_t>(to + 4 * k), wanted[k]);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string which = argv[2];
    Machine m;
    if (!m.open(argv[1])) return 1;
    if (which == "instructions") instructions(m);
    else functions(m);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
