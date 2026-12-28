// How fast the interpreter is, beside the code that the recompiler makes of the same functions (guest.cpp). The numbers are for README.md of the module; what is checked is that both
// give the same answers, and that nothing went wrong by an order of magnitude.
#include "../guest.hpp"
#include "speed4.h"
#include "speed5.h"
#include "speed6.h"

#include <bit>
#include <chrono>

using namespace interp_test;

namespace {

constexpr uint32_t kBytes = 1024, kWords = 64, kNumbers = 256, kFirst = kData, kSecond = kData + 0x1000;

constexpr A32InterpCosts kOnes;
const A32InterpCosts* g_costs;
uint64_t g_ran;
template <Isa isa> void counted(A32Context& c, uint8_t* base, uint32_t key) { g_ran += a32_interpret(c, base, key, isa, g_costs).instructions; }

uint32_t crc_of(const uint8_t* bytes, uint32_t count) {
    uint32_t crc = ~0u;
    for (uint32_t n = 0; n < count; ++n) { crc ^= bytes[n]; for (int bit = 0; bit < 8; ++bit) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320 : 0); }
    return ~crc;
}

struct Runner : Guest {
    std::vector<uint8_t> data = std::vector<uint8_t>(0x2000);                   // what kData has before each call
    std::vector<uint32_t> sorted;
    uint32_t crc = 0;
    float products = 0;
    Runner(const Program& p, const A32Module& module, bool translated) : Guest(p.isa) {
        for (const Segment& s : p.segments) std::copy(s.bytes.begin(), s.bytes.end(), ram.begin() + std::ptrdiff_t(s.address - kRam));
        if (translated) code.attach(module);
        host.miss = isa == Isa::V4T ? &counted<Isa::V4T> : isa == Isa::V5TE ? &counted<Isa::V5TE> : &counted<Isa::V6K>;
        host.poll = [](A32Context& g, uint8_t*) { g.budget = INT32_MAX; };
        c.budget = INT32_MAX;
        uint32_t random = 0x2545F491;
        for (uint32_t at = 0; at < 0x1000; at += 4) {
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            std::memcpy(&data[at], &random, 4);
            if (at < 4 * kWords) sorted.push_back(random);
        }
        std::sort(sorted.begin(), sorted.end());
        crc = crc_of(data.data(), kBytes);
    }
    void numbers() {                                                            // whole ones, so that the sum is exact in any order
        for (uint32_t n = 0; n < kNumbers; ++n) {
            const float a = float(n % 17), b = float(n % 5) - 2;
            std::memcpy(&data[4 * n], &a, 4);
            std::memcpy(&data[0x1000 + 4 * n], &b, 4);
            products += a * b;
        }
    }
    bool right(const std::string& name, uint32_t key) {
        uint8_t* const at = ram.data() + (kData - kRam);
        if (name == "crc" || name == "t_crc") return call(key, {kFirst, kBytes}) == crc;
        if (name == "fib" || name == "t_fib") return call(key, {15}) == 610;
        if (name == "dot") return std::bit_cast<float>(call(key, {kFirst, kSecond, kNumbers})) == products;
        std::memcpy(at, data.data(), 4 * kWords);                               // sort: it is in order after the first time
        return call(key, {kFirst, kWords}) == kFirst && !std::memcmp(at, sorted.data(), 4 * kWords);
    }
    // Calls a second.
    double rate(const std::string& name, uint32_t key) {
        using Clock = std::chrono::steady_clock;
        std::memcpy(ram.data() + (kData - kRam), data.data(), data.size());
        CHECK(right(name, key));
        for (uint32_t times = 1;; times *= 2) {
            bool good = true;
            const Clock::time_point start = Clock::now();
            for (uint32_t n = 0; n < times; ++n) good &= right(name, key);
            const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
            CHECK(good);
            if (seconds > 0.05 || !good) return times / seconds;
        }
    }
};

void measure(const std::filesystem::path& folder, const A32Module& module) {
    const Program p = hand::program(folder, module.name);
    CHECK_EQ(module.code_hash, code_hash(p));
    double translated = 0, interpreted = 0, costly = 0;                         // seconds for a million instructions of each function
    int count = 0;
    for (const Function& f : p.functions) {
        const uint32_t key = uint32_t(f.address);
        Runner fast(p, module, true), slow(p, module, false);
        if (f.name == "dot") { fast.numbers(); slow.numbers(); }
        g_costs = nullptr;
        g_ran = 0;
        const double fast_calls = fast.rate(f.name, key);
        CHECK_EQ(g_ran, 0u);                                                    // all of it was translated
        std::memcpy(slow.ram.data() + (kData - kRam), slow.data.data(), slow.data.size());
        CHECK(slow.right(f.name, key));
        const double instructions = double(g_ran);
        const double slow_calls = slow.rate(f.name, key);
        g_costs = &kOnes;
        const double costly_calls = slow.rate(f.name, key);
        std::printf("  %-4s %-6s %6.0f instructions: %6.0f million a second translated, %4.0f interpreted, %4.0f with the costs of a console\n", isa_name(p.isa), f.name.c_str(), instructions,
                    fast_calls * instructions / 1e6, slow_calls * instructions / 1e6, costly_calls * instructions / 1e6);
        CHECK(instructions > 1000 && slow_calls * instructions > 1e6);
        translated += 1e6 / (fast_calls * instructions);
        interpreted += 1e6 / (slow_calls * instructions);
        costly += 1e6 / (costly_calls * instructions);
        ++count;
    }
    std::printf("%s: %.0f million instructions a second translated, %.0f interpreted, %.0f with costs\n", isa_name(p.isa), count / translated, count / interpreted, count / costly);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    for (const A32Module* const module : {&speed4_module, &speed5_module, &speed6_module}) measure(argv[1], *module);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 3;                    // for one run of the CI, which prints only what fails: the numbers of src/legacy/arm_interp/README.md
}
