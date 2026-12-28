// One program, some of whose functions are translated and some interpreted: the guest of the recompiler's test of landings, which leaves its functions in every way that there is (setjmp and
// longjmp over three frames, frames that are thrown away, functions that replace each other, threads that the game's own code switches, calls between the two states). Whoever runs a
// function, the results are the same, and the host's stack stays where it is. It is translated without landings, so the middle of a function is always the interpreter's.
#include "a32/landing/hand.hpp"
#include "landing4.h"
#include "landing5.h"

#include "nue_legacy/arm_interp/interp.hpp"

using namespace hand;

static constexpr uint32_t kRoom = kRam + 0x8000, kHostFunction = 0x0F000000;

struct Mixture : Machine {
    const Program& p;
    std::vector<A32Entry> rows;
    A32Module module;
    // A bit for each row of the translated module: 1, it is there.
    Mixture(const Program& program, const A32Module& whole, uint64_t rows_that_stay) : p(program), module(whole) {
        for (const Segment& s : p.segments) std::copy(s.bytes.begin(), s.bytes.end(), ram.begin() + std::ptrdiff_t(s.address - kRam));
        for (uint32_t n = 0; n < whole.entry_count; ++n) if (rows_that_stay >> n & 1) rows.push_back(whole.entries[n]);
        module.entries = rows.data();
        module.entry_count = uint32_t(rows.size());
        code.attach(module);
        code.set(kHostFunction, [](A32Context& g, uint8_t*) { g_stack.look(); g.r[0] = g.r[1] = g.r[2] = g.r[3] = g.r[12] = 0xDEAD; g.r[15] = g.r[14]; });
        host.miss = whole.isa == Isa::V4T ? &a32_interpret_miss<Isa::V4T> : &a32_interpret_miss<Isa::V5TE>;
    }
    uint32_t call(const char* name, std::initializer_list<uint32_t> arguments) {
        g_stack = HostStack();
        c.r[13] = kStackTop;
        for (uint32_t n = 4; n < 12; ++n) c.r[n] = 0x40404040 + n;
        const uint32_t answer = a32_call(c, nullptr, key(p, name), arguments);
        CHECK(c.depth == 0 && c.leaving == 0 && c.r[13] == kStackTop);
        return answer;
    }
    // Everything the guest can do, a few times round.
    bool right(uint32_t times) {
        const int before = nue_test::failures();
        CHECK_EQ(call("pops", {times}), 5 * times);
        CHECK_EQ(call("states", {2 * times}), 101 * times);
        CHECK_EQ(call("tries", {kRoom, times, 7}), 7 * times);
        CHECK_EQ(call("t_tries", {kRoom}), 37u);
        CHECK_EQ(call("deep", {40}), 820u);
        CHECK_EQ(call("threads", {kRoom, times}), times);
        CHECK(word(kRoom + 8) == 2 * times - 1 && word(kRoom + 12) == 2 * times - 1);
        return nue_test::failures() == before;
    }
};

static void mixtures(const std::filesystem::path& folder, const A32Module& whole) {
    const Program p = program(folder, whole.name);
    CHECK_EQ(whole.code_hash, code_hash(p));
    const uint32_t count = whole.entry_count;
    CHECK(count > 20 && count < 64);
    const uint64_t all = (uint64_t(1) << count) - 1;
    std::vector<uint64_t> some = {0, all, all / 3, all / 3 * 2};                // nothing translated, everything, every other one
    for (uint32_t n = 0; n < count; ++n) {
        some.push_back(uint64_t(1) << n);
        some.push_back(all & ~(uint64_t(1) << n));
    }
    uint64_t random = 0x9E3779B97F4A7C15ull;
    for (uint32_t n = 0; n < 400; ++n) {
        random ^= random << 13;
        random ^= random >> 7;
        random ^= random << 17;
        some.push_back(random & all);
    }
    uint32_t wrong = 0;
    for (const uint64_t rows : some) {
        Mixture m(p, whole, rows);
        if (m.right(6)) continue;
        std::printf("  %s, with the rows %llx\n", whole.name, static_cast<unsigned long long>(rows));
        if (++wrong == 5) return;
    }
    std::printf("%s: %zu mixtures of %u functions\n", whole.name, some.size(), count);

    // A hundred thousand times each: the calls that are over have to go, on the host's stack and in the list of calls. How deep the first round goes is the measure.
    for (const uint64_t rows : {some[0], some[1], some[2], some[3], some[some.size() - 1]}) {
        Mixture m(p, whole, rows);
        constexpr uint32_t kTimes = 100000;
        const auto round = [&](const std::string& way, uint32_t times) {
            return way == "tries" ? m.call("tries", {kRoom, times, 7}) : way == "threads" ? m.call("threads", {kRoom, times}) : m.call(way.c_str(), {times});
        };
        const struct { const char* name; uint32_t times, answer; } kWays[] = {
            {"pops", kTimes, 5 * kTimes}, {"states", kTimes, kTimes / 2 * 101}, {"tries", kTimes, 7 * kTimes}, {"threads", kTimes / 5, kTimes / 5}};
        for (const auto& way : kWays) {
            round(way.name, 4);
            const size_t first = g_stack.used();
            CHECK_EQ(round(way.name, way.times), way.answer);
            std::printf("  %-8s %5zu bytes of the host's stack in four rounds, %5zu in all\n", way.name, first, g_stack.used());
            CHECK(g_stack.used() <= first + 4096);
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    mixtures(argv[1], landing4_module);
    mixtures(argv[1], landing5_module);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
