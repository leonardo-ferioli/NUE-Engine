// Runs every instruction with its registers in the context and in locals, on the same numbers.
#include "passes/both.hpp"

using namespace nue::legacy::ppc::test;

namespace {
Both* g_both;
Noise g_noise;
constexpr uint32_t kAt = kData + 0x400;

void put_word(uint8_t* p, uint32_t v) { to_be<uint32_t>(p, v); }
void put_doubleword(uint8_t* p, uint64_t v) { to_be<uint64_t>(p, v); }
double number() { const uint64_t n = g_noise.next(); return (n & 1 ? -1.0 : 1.0) * double(n >> 40) / double(1 << (n >> 8 & 15)); }      // never a NaN: which of two comes out is the host's affair
uint32_t single(double v) { const float f = float(v); uint32_t w; std::memcpy(&w, &f, sizeof w); return w; }

void fill(uint8_t* block) {
    static constexpr uint32_t kEdges[] = {0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 31, 32, 0x8000};
    for (uint32_t k = 0; k < kBlock; k += 8) put_doubleword(block + k, g_noise.next());
    for (uint32_t slot = 0; slot < 8; ++slot) {
        const uint64_t n = g_noise.next();
        if (n & 1) put_word(block + kGprs + 8 * slot, kEdges[n >> 8 & 7]);                                  // the one the 750 family loads, the high half for the Cell
        if (n & 2) put_word(block + kGprs + 8 * slot + 4, kEdges[n >> 16 & 7]);
    }
    for (uint32_t slot = 0; slot < 4; ++slot) {
        put_doubleword(block + kFprs + 16 * slot, std::bit_cast<uint64_t>(number()));
        put_word(block + kFprs + 16 * slot + 8, single(number()));
        put_word(block + kFprs + 16 * slot + 12, single(number()));
        for (uint32_t lane = 0; lane < 4; ++lane) put_word(block + kVectors + 16 * slot + 4 * lane, single(number()));
    }
    put_word(block + kXerWord, (uint32_t(g_noise.next()) & 0xE0000000) | 9);                                // 9: bytes for lswx and stswx
}

TEST_CASE(every_instruction) {
    Both& b = *g_both;
    b.each([](Machine& m) { m.hooks.timebase = [](PPCContext&) { return uint64_t(0x123456789ABCDEF0); }; });
    int functions = 0, wrong = 0;
    for (const FunctionSeed& f : b.plain.program.functions) {
        if (f.name.find("gpr_14") != std::string::npos) continue;
        ++functions;
        bool good = true, gives_back = true;
        for (int round = 0; round < 12 && good; ++round) {
            fill(b.plain.base + kAt);
            std::memcpy(b.fast.base + kAt, b.plain.base + kAt, kBlock);
            b.run(f.address, kAt);
            good = b.same_memory(kAt, kBlock) && b.same_kept(f.name.c_str());
            if (f.name[0] == '2') {
                PPCContext untouched = b.plain.ctx;
                mark_kept(untouched);
                gives_back = gives_back && kept(b.plain.ctx) == kept(untouched);
            }
        }
        CHECK(good);
        CHECK(gives_back);                                              // or the guest is wrong
        if (good || ++wrong > 30) continue;
        std::printf("  %s\n", f.name.c_str());
        for (uint32_t k = 0; k < kBlock; k += 4)
            if (!b.same_memory(kAt + k, 4)) std::printf("       block + %03x: %08x, and with the passes %08x\n", k, from_be<uint32_t>(b.plain.base + kAt + k), from_be<uint32_t>(b.fast.base + kAt + k));
    }
    std::printf("  %d functions\n", functions);
    CHECK(functions > 500);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    Both both;
    g_both = &both;
    CHECK(both.open(argv));
    if (nue_test::failures()) return 1;
    RUN(every_instruction);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
