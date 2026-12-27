// The two recompiled forms of the guest of fixed.hpp side by side: from the same memory and registers they leave the same memory, registers and bytes in the pipe, and ask
// the bridge the same. What the form without static_gqr does is compared with the model in run.cpp.
#include "on.h"
#include "off.h"

#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"
#include "quantized/fixed.hpp"

#include <cstring>
#include <string>
#include <vector>

using namespace nue::legacy::ppc;

namespace {
Program g_program;
uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }

struct Side {
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCHooks<PPCContext> hooks = PPCHooks<PPCContext>::defaults();
    PPCContext ctx;
    PPCPipe pipe;
    std::vector<uint8_t> memory = std::vector<uint8_t>(0x2000);
    std::vector<uint64_t> asked;

    explicit Side(const PPCModule& module) {
        ppc_add_module(table, module);
        hooks.load = [](PPCContext& c, uint8_t*, uint32_t a, uint32_t n) -> uint64_t {
            static_cast<Side*>(c.host)->asked.insert(static_cast<Side*>(c.host)->asked.end(), {a, n});
            return 0x0123456789ABCDEFull * (a | 1) >> (64 - 8 * n);
        };
        hooks.store = [](PPCContext& c, uint8_t*, uint32_t a, uint64_t v, uint32_t n) { static_cast<Side*>(c.host)->asked.insert(static_cast<Side*>(c.host)->asked.end(), {a, n, v}); };
        ppc_clear(ctx, table, hooks);
        ctx.host = this;
        ctx.pipe = &pipe;
    }
};
struct Both {
    Side on{on_module}, off{off_module};
    template <class F> void each(F f) { f(on); f(off); }
    void run(const std::string& name) {
        uint32_t at = 0;
        for (const FunctionSeed& f : g_program.functions) if (f.name == name) at = f.address;
        CHECK(at != 0);
        if (at) each([&](Side& s) { ppc_call(s.ctx, s.memory.data(), at); });
    }
    void compare(const std::string& what) {
        const bool same = on.memory == off.memory && on.asked == off.asked && on.pipe.count == off.pipe.count && !std::memcmp(on.pipe.bytes, off.pipe.bytes, on.pipe.count) &&
                          !std::memcmp(on.ctx.f, off.ctx.f, sizeof on.ctx.f) && !std::memcmp(on.ctx.r, off.ctx.r, sizeof on.ctx.r) && !std::memcmp(on.ctx.gqr, off.ctx.gqr, sizeof on.ctx.gqr);
        CHECK(same);
        if (!same) std::printf("  the two forms of \"%s\" differ\n", what.c_str());
    }
};
uint64_t some_value() {                                                 // a single between 2^-12 and 2^20, or something that is no ordinary number
    static constexpr uint64_t kOdd[] = {0, 0x8000000000000000, 0x7FF0000000000000, 0xFFF0000000000000, 0x7FFA000000000000, 0xFFF4000000000000, 0x36A0000000000000, 0xC7EFFFFFE0000000};
    const uint64_t r = noise();
    return r % 6 == 0 ? kOdd[r >> 32 & 7] : (r & 0x8000000000000000ull) | (1011 + (r >> 55 & 31)) << 52 | (r & 0x000FFFFFE0000000ull);
}

TEST_CASE(every_format) {
    int with_bridge = 0, with_pipe = 0;
    for (int round = 0; round < 400; ++round)
        for (int gqr = 0; gqr < 8; ++gqr)
            for (int w = 0; w < 2; ++w) {
                static Both b;
                uint64_t pair[2] = {some_value(), some_value()};
                std::vector<uint8_t> bytes(b.on.memory.size());
                for (uint8_t& v : bytes) v = uint8_t(noise() >> 9);
                const uint32_t written[2] = {uint32_t(noise()), uint32_t(noise())};
                const uint32_t place = 0x400 + uint32_t(noise() % 512), far = kFixedSlow + uint32_t(noise() % 0x1000);
                const auto prepare = [&](uint32_t r4, uint32_t r5, uint32_t r6) {
                    b.each([&](Side& s) {
                        s.memory = bytes;
                        s.asked.clear();
                        s.pipe.count = 0;
                        std::memcpy(s.ctx.gqr, kSystemGqr, sizeof kSystemGqr);                               // as the system leaves them
                        s.ctx.r3.u64 = written[0];
                        s.ctx.r7.u64 = written[1];
                        s.ctx.r4.u64 = r4;
                        s.ctx.r5.u64 = r5;
                        s.ctx.r6.u64 = r6;
                        std::memcpy(&s.ctx.f3, pair, sizeof pair);
                    });
                    b.run("write");
                };
                const std::string which = " " + std::to_string(gqr) + " " + std::to_string(w);
                for (const uint32_t at : {place, far}) {
                    prepare(at, 0, 0);
                    b.run("load" + which);
                    b.compare("load" + which);
                    prepare(at, 0, 0);
                    b.run("store" + which);
                    b.compare("store" + which);
                    with_bridge += b.on.asked.size() == 3;
                    CHECK_EQ(b.on.asked.empty(), at == place);
                }
                prepare(place, place + 600, 16);
                b.run("walk" + which);
                b.compare("walk" + which);
                CHECK_EQ(b.on.ctx.r4.u32, place + 8);
                CHECK_EQ(b.on.ctx.r5.u32, place + 616);
                CHECK(b.on.asked.empty());
                prepare(kFixedPipe + 0x800, 0, 0);
                b.run("pipe" + which);
                b.compare("pipe" + which);
                with_pipe += b.on.pipe.count != 0;
                CHECK(b.on.asked.empty() && b.on.memory == bytes);
            }
    CHECK_EQ(with_bridge, 400 * 16);
    CHECK_EQ(with_pipe, 400 * 16);
}

TEST_CASE(a_list_of_points) {
    constexpr uint32_t kMatrix = 0x100, kPoints = 0x200, kResult = 0x800, kCount = 60;
    Both b;
    b.each([&](Side& s) {
        const float matrix[8] = {0.5f, -1.25f, 2, 100, 0.75f, 3, -0.125f, 7};
        for (uint32_t n = 0; n < 8; ++n) { uint32_t v; std::memcpy(&v, &matrix[n], 4); ppc_store_frame<uint32_t>(s.memory.data(), kMatrix + 4 * n, v); }
        for (uint32_t n = 0; n < 3 * kCount; ++n) ppc_store_frame<uint16_t>(s.memory.data(), kPoints + 2 * n, uint16_t(n * 2741 + 17));
        std::memcpy(s.ctx.gqr, kSystemGqr, sizeof kSystemGqr);
        s.ctx.r3.u64 = kMatrix;
        s.ctx.r4.u64 = kPoints;
        s.ctx.r5.u64 = kResult;
        s.ctx.r6.u64 = kCount;
    });
    b.run("transform");
    b.compare("transform");
    for (uint32_t n = 0; n < kCount; ++n) {                             // small whole numbers and halves: exact in single, so any way to add them up gives this
        const auto point = [&](uint32_t k) { return float(int16_t(uint16_t((3 * n + k) * 2741 + 17))) / 1024; };
        const float x = 0.5f * point(0) - 1.25f * point(1) + 2 * point(2) + 100, y = 0.75f * point(0) + 3 * point(1) - 0.125f * point(2) + 7;
        const auto result = [&](uint32_t k) { const uint32_t v = ppc_load_frame<uint32_t>(b.on.memory.data(), kResult + 16 * n + 4 * k); float f; std::memcpy(&f, &v, 4); return f; };
        const auto colour = [&](uint32_t k) { return int(b.on.memory[kResult + 16 * n + 8 + k]); };
        const auto clamped = [](float v) { return v < 0 ? 0 : v > 255 ? 255 : int(v); };
        CHECK_NEAR(result(0), x, 1e-4);
        CHECK_NEAR(result(1), y, 1e-4);
        CHECK_EQ(colour(0), clamped(result(0)));
        CHECK_EQ(colour(1), clamped(result(1)));
        CHECK_EQ(colour(2), clamped(result(1)));
    }
}
}  // namespace

int main(int argc, char** argv) {
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "on", g_program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    RUN(every_format);
    RUN(a_list_of_points);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
