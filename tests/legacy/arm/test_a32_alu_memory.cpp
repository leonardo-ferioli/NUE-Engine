// memory.h: every access of the three processors in both models at every address of two words, against bytes put together by hand. And which accesses reach the console.
#include "nue_legacy/arm/a32/memory.h"
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_test.h"

#include <vector>

using namespace nue::legacy::arm;

static constexpr uint8_t kBytes[16] = {0x81, 0x72, 0xF3, 0x04, 0x15, 0xA6, 0x37, 0xC8, 0x59, 0xEA, 0x6B, 0x9C, 0x2D, 0xBE, 0x4F, 0xD0};
static uint32_t bytes(const uint8_t* from, uint32_t n) { uint32_t v = 0; while (n) v = v << 8 | from[--n]; return v; }
static uint32_t turned(uint32_t v, uint32_t n) { while (n--) v = v >> 1 | v << 31; return v; }
static uint32_t extended(uint32_t v, uint32_t bits) { return v >> (bits - 1) & 1 ? v - (1u << bits) : v; }

struct Pages {
    A32Core core;
    std::vector<uint8_t> memory = std::vector<uint8_t>(kA32PageBytes);
    std::vector<uint8_t*> table = std::vector<uint8_t*>(kA32Pages);
    Pages() {
        table[0] = table[3] = memory.data();                                // page 3 is page 0 again
        core.c.read_pages = core.c.write_pages = table.data();
        std::memcpy(memory.data(), kBytes, sizeof kBytes);
    }
};

template <A32Memory m, int arch> static void loads(A32Context& c, uint8_t* base) {
    for (uint32_t a = 0; a < 8; ++a) {
        const uint32_t word = bytes(kBytes + (a & ~3u), 4), half = bytes(kBytes + (a & ~1u), 2);
        CHECK_EQ((a32_ldrb<m>(c, base, a)), uint32_t(kBytes[a]));
        CHECK_EQ((a32_ldrsb<m>(c, base, a)), extended(kBytes[a], 8));
        CHECK_EQ((a32_ld32<m>(c, base, a)), word);
        if constexpr (arch >= 6) {                                          // the ARM11 reads what is there
            CHECK_EQ((a32_ldr<m, arch>(c, base, a)), bytes(kBytes + a, 4));
            CHECK_EQ((a32_ldrh<m, arch>(c, base, a)), bytes(kBytes + a, 2));
            CHECK_EQ((a32_ldrsh<m, arch>(c, base, a)), extended(bytes(kBytes + a, 2), 16));
        } else {
            CHECK_EQ((a32_ldr<m, arch>(c, base, a)), turned(word, a % 4 * 8));
            CHECK_EQ((a32_ldrh<m, arch>(c, base, a)), arch == 4 ? turned(half, a % 2 * 8) : half);
            CHECK_EQ((a32_ldrsh<m, arch>(c, base, a)), arch == 4 && a % 2 ? extended(kBytes[a], 8) : extended(half, 16));
        }
    }
}
template <A32Memory m, int arch> static void stores(A32Context& c, uint8_t* base, uint8_t* memory) {
    for (uint32_t a = 0; a < 8; ++a) {
        const auto check = [&](uint32_t at, uint32_t n) {                   // the bytes from `at` are those of 0xD4C3B2A1, and no other one changed
            for (uint32_t k = 0; k < sizeof kBytes; ++k) CHECK_EQ(memory[k], uint8_t(k >= at && k < at + n ? 0xD4C3B2A1u >> (8 * (k - at)) : kBytes[k]));
            std::memcpy(memory, kBytes, sizeof kBytes);
        };
        a32_strb<m>(c, base, a, 0xD4C3B2A1);
        check(a, 1);
        a32_strh<m, arch>(c, base, a, 0xD4C3B2A1);
        check(arch >= 6 ? a : a & ~1u, 2);
        a32_str<m, arch>(c, base, a, 0xD4C3B2A1);
        check(arch >= 6 ? a : a & ~3u, 4);
        a32_st32<m>(c, base, a, 0xD4C3B2A1);
        check(a & ~3u, 4);
        CHECK_EQ((a32_swpb<m>(c, base, a, 0xD4C3B2A1)), uint32_t(kBytes[a]));
        check(a, 1);
        if (arch >= 6 && a % 4) continue;                                   // refused by the ARM11
        CHECK_EQ((a32_swp<m, arch>(c, base, a, 0xD4C3B2A1)), turned(bytes(kBytes + (a & ~3u), 4), a % 4 * 8));
        check(a & ~3u, 4);
    }
}

TEST_CASE(paged) {
    Pages p;
    loads<A32Memory::Pages, 4>(p.core.c, nullptr);
    loads<A32Memory::Pages, 5>(p.core.c, nullptr);
    loads<A32Memory::Pages, 6>(p.core.c, nullptr);
    stores<A32Memory::Pages, 4>(p.core.c, nullptr, p.memory.data());
    stores<A32Memory::Pages, 5>(p.core.c, nullptr, p.memory.data());
    stores<A32Memory::Pages, 6>(p.core.c, nullptr, p.memory.data());
    CHECK_EQ((a32_ldr<A32Memory::Pages, 4>(p.core.c, nullptr, 3 * kA32PageBytes + 8)), 0x9C6BEA59u);
}
TEST_CASE(flat) {
    A32Core core;
    alignas(16) uint8_t memory[16];
    std::memcpy(memory, kBytes, sizeof kBytes);
    loads<A32Memory::Flat, 4>(core.c, memory);
    loads<A32Memory::Flat, 6>(core.c, memory);
    stores<A32Memory::Flat, 5>(core.c, memory, memory);
    stores<A32Memory::Flat, 6>(core.c, memory, memory);
}

struct Asked { uint32_t address, bytes, value; bool write; };
static std::vector<Asked> g_asked;
TEST_CASE(registers) {
    Pages p;
    A32Host host = a32_default_host();
    host.read = [](A32Context&, uint32_t a, uint32_t n) -> uint32_t { g_asked.push_back({a, n, 0, false}); return 0xFEDCBA98; };
    host.write = [](A32Context&, uint32_t a, uint32_t v, uint32_t n) { g_asked.push_back({a, n, v, true}); };
    A32Context& c = p.core.c;
    c.host = &host;
    constexpr A32Memory m = A32Memory::Pages;
    // Through a page that is null and above the pages: the address is a multiple of the size, and what comes back is cut to it.
    CHECK_EQ((a32_ldrh<m, 5>(c, nullptr, 0x04000005)), 0xBA98u);
    CHECK_EQ((a32_ldrsb<m>(c, nullptr, 0x04000007)), 0xFFFFFF98u);
    CHECK_EQ((a32_ldr<m, 4>(c, nullptr, 0xFFFF0002)), 0xBA98FEDCu);
    a32_strh<m, 4>(c, nullptr, 0x04000209, 0x12345678);
    a32_str<m, 5>(c, nullptr, 0x10000003, 0x12345678);
    a32_strb<m>(c, nullptr, 0x0FFFFFFF, 0x12345678);
    const Asked want[] = {{0x04000004, 2, 0, false}, {0x04000007, 1, 0, false}, {0xFFFF0000, 4, 0, false}, {0x04000208, 2, 0x5678, true}, {0x10000000, 4, 0x12345678, true}, {0x0FFFFFFF, 1, 0x78, true}};
    CHECK_EQ(g_asked.size(), std::size(want));
    for (size_t n = 0; n < std::size(want) && n < g_asked.size(); ++n)
        CHECK(g_asked[n].address == want[n].address && g_asked[n].bytes == want[n].bytes && g_asked[n].value == want[n].value && g_asked[n].write == want[n].write);
}

TEST_MAIN_BEGIN
RUN(paged);
RUN(flat);
RUN(registers);
TEST_MAIN_END
