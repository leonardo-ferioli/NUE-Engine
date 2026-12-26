// Runs the recompiled test guest (make_guest.cpp) in an ArenaMemory: big-endian loads and stores, a loop, a guest call through a function pointer, VMX.
#include "ppc_recomp_shared.h"

#include "nue_legacy/x360/guest.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace x360 = nue::legacy::x360;
static int failures = 0;
#define CHECK(c) ((c) ? void() : (std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c), void(++failures)))

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    const std::vector<char> image((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const std::string test = argv[2];

    nue_result error = NUE_OK;
    auto memory = nue::legacy::ArenaMemory::create(x360::arena_config(), &error);
    if (!memory) return std::printf("no arena: %d\n", int(error)), 1;
    const x360::ImageLayout layout = NUE_X360_IMAGE_LAYOUT();
    CHECK(x360::load(*memory, layout, image.data(), image.size(), PPCFuncMappings) == NUE_OK);

    uint8_t* base = memory->base();
    const uint32_t stack = memory->alloc(65536), data = memory->alloc(256);
    CHECK(stack >= 0x40000000u && data >= 0x40000000u && data < 0x7F000000u);
    PPCContext ctx{};
    ctx.fpscr.loadFromHost();
    ctx.r1.u64 = stack + 65536 - 256;
    // the functions in the order make_guest writes them: add, fold, vadd, chain, copy16, shifts
    const uint32_t add = 0x82001000u, fold = add + 8, vadd = fold + 24 * 4, chain = vadd + 5 * 4, copy16 = chain + 13 * 4, shifts = copy16 + 8 * 4;

    if (test == "scalar") {
        const uint32_t values[] = { 1, 0x100, 0x12340000, 0xFFFFFFFF, 41 };
        uint32_t expected = 0, i = 0;
        for (uint32_t v : values) { expected += v; CHECK(x360::store_be(*memory, data + 4 * i++, v)); }
        CHECK(base[data + 7] == 0 && base[data + 6] == 1);   // 0x100, big-endian in guest memory
        ctx.r3.u64 = data; ctx.r4.u64 = i; ctx.r5.u64 = add;
        ctx.r31.u64 = 0x1122334455667788ull;
        const uint64_t sp = ctx.r1.u64;
        PPC_CALL_INDIRECT_FUNC(fold);
        uint32_t stored = 0;
        CHECK(x360::load_be(*memory, data + 4 * i, &stored));
        CHECK(ctx.r3.u32 == expected);
        CHECK(stored == expected);
        CHECK(ctx.r1.u64 == sp && ctx.r31.u64 == 0x1122334455667788ull);   // the callee restored them from the guest stack
    } else if (test == "calls") {
        ctx.r3.u64 = 100; ctx.r4.u64 = 7;
        ctx.r31.u64 = 0x1122334455667788ull;
        const uint64_t sp = ctx.r1.u64;
        PPC_CALL_INDIRECT_FUNC(chain);
        CHECK(ctx.r3.u32 == 114);
        CHECK(ctx.r1.u64 == sp && ctx.r31.u64 == 0x1122334455667788ull);
        // where the last call came from, for walks of the guest stack: chain's own frame is 112 bytes below
        uint32_t from = 0;
        CHECK(x360::load_be(*memory, uint32_t(sp) - 112 - 8, &from));
#ifdef PPC_CONFIG_VOLATILE_AS_LOCAL
        CHECK(from == chain + 8 * 4);
#endif
    } else if (test == "vector") {
        for (uint32_t i = 0; i < 4; ++i) {
            CHECK(x360::store_be(*memory, data + 4 * i, 1.5f + float(i)));
            CHECK(x360::store_be(*memory, data + 16 + 4 * i, 10.0f * float(i)));
        }
        ctx.r3.u64 = data; ctx.r4.u64 = data + 16; ctx.r5.u64 = data + 32;
        PPC_CALL_INDIRECT_FUNC(vadd);
        for (uint32_t i = 0; i < 4; ++i) {
            float v = 0;
            CHECK(x360::load_be(*memory, data + 32 + 4 * i, &v));
            CHECK(v == 1.5f + 11.0f * float(i));
        }
    } else if (test == "unaligned") {
        // every pair of offsets: 16 bytes arrive, the ones around them stay
        for (uint32_t from = 0; from < 16; ++from)
            for (uint32_t to = 0; to < 16; ++to) {
                for (uint32_t i = 0; i < 48; ++i) { base[data + i] = uint8_t(i + 1); base[data + 64 + i] = 0xEE; }
                const uint32_t word = data + 128 + (to & 12);
                ctx.r3.u64 = data + from; ctx.r4.u64 = data + 64 + 8 + to; ctx.r5.u64 = word + (to & 3);
                PPC_CALL_INDIRECT_FUNC(copy16);
                bool good = true;
                for (uint32_t i = 0; i < 48; ++i) {
                    const bool inside = i >= 8 + to && i < 24 + to;
                    good &= base[data + 64 + i] == (inside ? uint8_t(from + i - 8 - to + 1) : 0xEE);
                }
                for (uint32_t i = 0; i < 4; ++i) good &= base[word + i] == uint8_t(from + (to & 12) + i + 1);
                CHECK(good);
            }
    } else if (test == "shifts") {
        const uint32_t a[] = { 0x80000001, 0x12345678, 0xFFFFFFFF, 0x80000000 }, n[] = { 1, 0xFFFFFFE4, 31, 32 };      // only the lower five bits count
        for (uint32_t i = 0; i < 4; ++i) CHECK(x360::store_be(*memory, data + 4 * i, a[i]) && x360::store_be(*memory, data + 16 + 4 * i, n[i]));
        ctx.r3.u64 = data; ctx.r4.u64 = data + 16; ctx.r5.u64 = data + 32;
        PPC_CALL_INDIRECT_FUNC(shifts);
        for (uint32_t i = 0; i < 4; ++i) {
            uint32_t left = 0, right = 0, signed_right = 0;
            CHECK(x360::load_be(*memory, data + 32 + 4 * i, &left) && x360::load_be(*memory, data + 48 + 4 * i, &right) && x360::load_be(*memory, data + 64 + 4 * i, &signed_right));
            CHECK(left == a[i] << (n[i] & 31) && right == a[i] >> (n[i] & 31) && signed_right == uint32_t(int32_t(a[i]) >> (n[i] & 31)));
        }
    } else if (test == "half_float") {
        CHECK(ppc_half_to_float(0x3C00) == 1.0f && ppc_half_to_float(0xC100) == -2.5f);
        CHECK(ppc_half_to_float(0x7FFF) == 131008.0f);                                   // no inf or NaN on the console
        CHECK(ppc_half_to_float(0x03FF) == 0.0f && ppc_half_to_float(0x0400) == 0x1p-14f);   // denormals flush
        for (uint32_t h = 0; h < 0x10000; ++h) {
            const uint16_t expected = (h & 0x7C00) ? uint16_t(h) : uint16_t(h & 0x8000);
            if (ppc_float_to_xenos_half(ppc_half_to_float(uint16_t(h))) != expected) { CHECK(!"round trip"); break; }
        }
    } else if (test == "rounding") {
        // each guest mode really rounds that way on this host, and reads back as itself (mffs / mtfsf)
        const uint32_t host = ctx.fpscr.csr;
        volatile double one = 1.0, minus_one = -1.0, three = 3.0;
        volatile double third[4], minus_third[4];   // volatile: the divisions stay between the mode changes
        uint32_t read_back[4];
        for (uint32_t mode = 0; mode < 4; ++mode) {
            ctx.fpscr.storeFromGuest(mode);
            third[mode] = one / three;
            minus_third[mode] = minus_one / three;
            read_back[mode] = ctx.fpscr.loadFromHost();
        }
        ctx.fpscr.setcsr(host);
        for (uint32_t mode = 0; mode < 4; ++mode) CHECK(read_back[mode] == mode);
        const double low = 0x1.5555555555555p-2, high = 0x1.5555555555556p-2;   // the doubles around 1/3; the nearest is the low one
        CHECK(third[PPC_ROUND_NEAREST] == low && minus_third[PPC_ROUND_NEAREST] == -low);
        CHECK(third[PPC_ROUND_TOWARD_ZERO] == low && minus_third[PPC_ROUND_TOWARD_ZERO] == -low);
        CHECK(third[PPC_ROUND_UP] == high && minus_third[PPC_ROUND_UP] == -low);
        CHECK(third[PPC_ROUND_DOWN] == low && minus_third[PPC_ROUND_DOWN] == -high);
    } else if (test == "layout") {
        x360::ImageLayout bad = layout;
        bad.function_table = bad.image_base;   // over the image
        CHECK(x360::load(*memory, bad, image.data(), image.size(), PPCFuncMappings) == NUE_ERR_INVALID_ARGUMENT);
        bad = layout;
        bad.function_table = 0xFFFFFFF0ull;    // past 4 GiB
        CHECK(x360::load(*memory, bad, image.data(), image.size(), PPCFuncMappings) == NUE_ERR_INVALID_ARGUMENT);
        CHECK(x360::load(*memory, layout, image.data(), size_t(layout.image_size) + 1, PPCFuncMappings) == NUE_ERR_INVALID_ARGUMENT);
        CHECK((PPC_LOOKUP_FUNC(base, add + 4)) == nullptr);   // not a function start
        uint32_t v = 0;
        CHECK(!x360::load_be(*memory, 0x10000000u, &v));    // not mapped
    } else {
        return 2;
    }
    std::printf("%s: %s\n", test.c_str(), failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
