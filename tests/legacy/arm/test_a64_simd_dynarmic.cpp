// Known answers for Advanced SIMD from Dynarmic's tests/A64/a64.cpp (azahar-emu/dynarmic a46601580d55, 0BSD, src/legacy/arm/third_party/dynarmic/LICENSE.txt), whose
// authors held them against a processor. The operands and results are theirs, the lower half first; the registers are renamed to v0, v1 and v2.
#include "a64/vector/known.hpp"

using namespace vector_test;
using namespace nue::legacy::arm;

// For a series that does not say whether QC was set.
#define ANSWER(word, operands, wanted, ...) KNOWN_ALL(word, operands, wanted, 0, Stops::Unsaid, __VA_ARGS__)

TEST_CASE(sums_across) {
    const Operands ones{0, q(0x0101010101010101, 0x0101010101010101), q(0x0101010101010101, 0x0101010101010101)}, full{0, ~U128(0), 0};
    KNOWN(two(0x0E31B800), ones, q(0x08), a64_addv<uint8_t, 8>(N));
    KNOWN(two(0x4E31B800), ones, q(0x10), a64_addv<uint8_t, 16>(N));
    KNOWN(two(0x0E71B800), ones, q(0x0404), a64_addv<uint16_t, 4>(N));
    KNOWN(two(0x4E71B800), ones, q(0x0808), a64_addv<uint16_t, 8>(N));
    KNOWN(three(0x0EA0BC00), ones, q(0x0202020202020202), a64_addp<uint32_t, 2>(N, M));
    KNOWN(two(0x4EB1B800), ones, q(0x04040404), a64_addv<uint32_t, 4>(N));
    KNOWN(two(0x2E303800), full, q(0x7F8), a64_addlv<uint8_t, 8>(N));
    KNOWN(two(0x6E303800), full, q(0xFF0), a64_addlv<uint8_t, 16>(N));
    KNOWN(two(0x2E703800), full, q(0x3FFFC), a64_addlv<uint16_t, 4>(N));
    KNOWN(two(0x6E703800), full, q(0x7FFF8), a64_addlv<uint16_t, 8>(N));
    KNOWN(two(0x2EA02800), full, q(0x1FFFFFFFE), a64_addlp<uint32_t, 2>(N));
    KNOWN(two(0x6EB03800), full, q(0x3FFFFFFFC), a64_addlv<uint32_t, 4>(N));
    KNOWN(two(0x0E303800), full, q(0xFFF8), a64_addlv<int8_t, 8>(N));
    KNOWN(two(0x4E303800), full, q(0xFFF0), a64_addlv<int8_t, 16>(N));
    KNOWN(two(0x0E703800), full, q(0xFFFFFFFC), a64_addlv<int16_t, 4>(N));
    KNOWN(two(0x4E703800), full, q(0xFFFFFFF8), a64_addlv<int16_t, 8>(N));
    KNOWN(two(0x0EA02800), full, q(0xFFFFFFFFFFFFFFFE), a64_addlp<int32_t, 2>(N));
    KNOWN(two(0x4EB03800), full, q(0xFFFFFFFFFFFFFFFC), a64_addlv<int32_t, 4>(N));
}

TEST_CASE(saturating_sums) {
    const U128 small = q(0x7F7F7F7F7F7F7F7F, 0x7FFFFFFF7FFF7FFF), mixed = q(0x8010FF00807F0000, 0x8000000080008000);
    const Operands sum{0, small, mixed}, difference{0, mixed, small};
    ANSWER(three(0x6E200C00), sum, q(0xFF8FFF7FFFFE7F7F, ~0ull), a64_qadd<uint8_t, 16>(c, N, M));
    ANSWER(three(0x4E200C00), sum, q(0xFF7F7E7FFF7F7F7F, ~0ull), a64_qadd<int8_t, 16>(c, N, M));
    ANSWER(three(0x6E600C00), sum, q(0xFF8FFFFFFFFE7F7F, ~0ull), a64_qadd<uint16_t, 8>(c, N, M));
    ANSWER(three(0x4E600C00), sum, q(0xFF8F7E7FFFFE7F7F, ~0ull), a64_qadd<int16_t, 8>(c, N, M));
    ANSWER(three(0x6EA00C00), sum, q(0xFF907E7FFFFE7F7F, ~0ull), a64_qadd<uint32_t, 4>(c, N, M));
    ANSWER(three(0x4EA00C00), sum, q(0xFF907E7FFFFE7F7F, ~0ull), a64_qadd<int32_t, 4>(c, N, M));
    ANSWER(three(0x6EE00C00), sum, q(0xFF907E7FFFFE7F7F, ~0ull), a64_qadd<uint64_t, 2>(c, N, M));
    ANSWER(three(0x4EE00C00), sum, q(0xFF907E7FFFFE7F7F, ~0ull), a64_qadd<int64_t, 2>(c, N, M));
    ANSWER(three(0x6E202C00), difference, q(0x0100800001000000, 0x0100000001000100), a64_qsub<uint8_t, 16>(c, N, M));
    ANSWER(three(0x4E202C00), difference, q(0x8091808180008181, 0x8001010180018001), a64_qsub<int8_t, 16>(c, N, M));
    ANSWER(three(0x6E602C00), difference, q(0x00917F8101000000, 0x0001000000010001), a64_qsub<uint16_t, 8>(c, N, M));
    ANSWER(three(0x4E602C00), difference, q(0x8000800080008081, 0x8000000180008000), a64_qsub<int16_t, 8>(c, N, M));
    ANSWER(three(0x6EA02C00), difference, q(0x00917F8100FF8081, 0x0000000100010001), a64_qsub<uint32_t, 4>(c, N, M));
    ANSWER(three(0x4EA02C00), difference, q(0x8000000080000000, 0x8000000080000000), a64_qsub<int32_t, 4>(c, N, M));
    ANSWER(three(0x6EE02C00), difference, q(0x00917F8100FF8081, 0x0000000100010001), a64_qsub<uint64_t, 2>(c, N, M));
    ANSWER(three(0x4EE02C00), difference, q(0x8000000000000000, 0x8000000000000000), a64_qsub<int64_t, 2>(c, N, M));
}

TEST_CASE(shifts_by_a_register) {
    const U128 all = ~U128(0);
    KNOWN(three(0x4E204400), (Operands{0, q(0x8080808080808080, ~0ull), q(0xEFF0FAFBFCFDFEFF, 0x0807050403020100)}), q(0xFFFFFEFCF8F0E0C0, 0x0080E0F0F8FCFEFF), a64_shlv<int8_t, 16>(N, M));
    KNOWN(three(0x4E604400), (Operands{0, q(0x8000800080008000, ~0ull), q(0x00FCFFFDFFFEFFFF, 0xFF04000300020001)}), q(0xF800F000E000C000, 0xFFF0FFF8FFFCFFFE), a64_shlv<int16_t, 8>(N, M));
    KNOWN(three(0x4EA04400), (Operands{0, q(0x8000000080000000, ~0ull), q(0x000000FDFFFFFFFE, 0xFFFFFF0200000001)}), q(0xF0000000E0000000, 0xFFFFFFFCFFFFFFFE), a64_shlv<int32_t, 4>(N, M));
    KNOWN(three(0x4EE04400), (Operands{0, q(0x8000000000000000, ~0ull), q(0xFFFFFFFFFFFFFFFF, 0x0000000000000001)}), q(0xC000000000000000, 0xFFFFFFFFFFFFFFFE), a64_shlv<int64_t, 2>(N, M));
    KNOWN(three(0x4EE04400), (Operands{0, q(0x8000000000000000, ~0ull), q(0x00000000000000FF, 0xFFFFFFFFFFFFFF01)}), q(0xC000000000000000, 0xFFFFFFFFFFFFFFFE), a64_shlv<int64_t, 2>(N, M));
    KNOWN(three(0x6E204400), (Operands{0, all, q(0x10FE0E0D0C0B0A09, 0x0807050403020100)}), q(0x003F000000000000, 0x0080E0F0F8FCFEFF), a64_shlv<uint8_t, 16>(N, M));
    KNOWN(three(0x2E204400), (Operands{0, q(0x8080808080808080), q(0xF6F7F8F9FAFBFCFD)}), q(0x0000000102040810), a64_shlv<uint8_t, 8>(N, M));
    KNOWN(three(0x6E604400), (Operands{0, all, q(0xFFFE000700060005, 0x0004000300020001)}), q(0x3FFFFF80FFC0FFE0, 0xFFF0FFF8FFFCFFFE), a64_shlv<uint16_t, 8>(N, M));
    KNOWN(three(0x2E604400), (Operands{0, q(0x80000001FFFFFFFF), q(0x00F1FF0F00F08010)}), q(0x0001800000000000), a64_shlv<uint16_t, 4>(N, M));
    KNOWN(three(0x6EA04400), (Operands{0, all, q(0xFFFFFFFE00000003, 0x0000000200000001)}), q(0x3FFFFFFFFFFFFFF8, 0xFFFFFFFCFFFFFFFE), a64_shlv<uint32_t, 4>(N, M));
    KNOWN(three(0x2EA04400), (Operands{0, q(0x8000000000000001), q(0x000000E18000001F)}), q(0x0000000180000000), a64_shlv<uint32_t, 2>(N, M));
    KNOWN(three(0x6EE04400), (Operands{0, all, q(0xFFFFFFFFFFFFFFFE, 0x0000000000000001)}), q(0x3FFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFE), a64_shlv<uint64_t, 2>(N, M));
    KNOWN(three(0x6EE04400), (Operands{0, q(0x8000000000000000, 1), q(0x00000000000000C1, 0xFF0000000000003F)}), q(1, 0x8000000000000000), a64_shlv<uint64_t, 2>(N, M));
    KNOWN(three(0x6EA05400), (Operands{0, q(0xFFFFFFFF18BA6A6A, 0x7FFFFFFF943B954F), q(0xFFFFFFE080000013, 0x00AABBE1ABCDEF21)}), q(0x0000000153500000, 0x0000000100000000), a64_rshlv<uint32_t, 4>(N, M));
    KNOWN(three(0x6EA05400), (Operands{0, q(0x0000000B0000000F, ~0ull), q(0x000000FDFEDCBAFD, 0x000000FF00000001)}), q(0x0000000100000002, 0x80000000FFFFFFFE), a64_rshlv<uint32_t, 4>(N, M));
    KNOWN(three(0x6EE05400), (Operands{0, q(0x824817DF73ADCA9F, 0x35E511704656E7A4), q(0x2A, 0xFFFFFFFFFFFFFFC9)}), q(0xB72A7C0000000000, 0x6C), a64_rshlv<uint64_t, 2>(N, M));
    KNOWN(three(0x6EE05400), (Operands{0, q(0xFFFFFFFFFFFFFFFF, 0x96DC5C140705CD04), q(0xFFFFFFFFFFFFFFC1, 0x00555555555555F5)}), q(2, 0x12DB8B8280E0BA), a64_rshlv<uint64_t, 2>(N, M));
}

TEST_CASE(moves_of_lanes) {
    KNOWN(two(0x6E204800), (Operands{0, q(0xEFF0FAFBFCFDFEFF, 0xFF7F3F1F0F070301), 0}), q(0, 0x0001020304050607), a64_clz<uint8_t, 16>(N));
    KNOWN(two(0x6E604800), (Operands{0, q(0xFFFCFFFDFFFEFFFF, 0x000F000700030001), 0}), q(0, 0x000C000D000E000F), a64_clz<uint16_t, 8>(N));
    KNOWN(two(0x6EA04800), (Operands{0, q(0xFFFFFFFDFFFFFFFE, 0x0000000300000001), 0}), q(0, 0x0000001E0000001F), a64_clz<uint32_t, 4>(N));
    KNOWN(two(0x0E212800), (Operands{~U128(0), q(0x3333222211110000, 0x7777666655554444), 0}), q(0x7766554433221100), a64_xtn<uint8_t>(N));
    KNOWN(two(0x0E612800), (Operands{~U128(0), q(0x1111111100000000, 0x3333333322222222), 0}), q(0x3333222211110000), a64_xtn<uint16_t>(N));
    KNOWN(two(0x0EA12800), (Operands{~U128(0), q(0, 0x1111111111111111), 0}), q(0x1111111100000000), a64_xtn<uint32_t>(N));

    const Operands doubles{0, q(0xF0F1F2F3F4F5F6F7, 0xE0E1E2E3E4E5E6E7), q(0xA0A1A2A3A4A5A6A7, 0xB0B1B2B3B4B5B6B7)};
    KNOWN(three(0x4EC01800), doubles, q(0xF0F1F2F3F4F5F6F7, 0xA0A1A2A3A4A5A6A7), a64_uzp1<uint64_t, 2>(N, M));
    KNOWN(three(0x4EC05800), doubles, q(0xE0E1E2E3E4E5E6E7, 0xB0B1B2B3B4B5B6B7), a64_uzp2<uint64_t, 2>(N, M));
    const Operands words{0, q(0xF4F5F6F7F0F1F2F3, 0xE4E5E6E7E0E1E2E3), q(0xA4A5A6A7A0A1A2A3, 0xB4B5B6B7B0B1B2B3)};
    KNOWN(three(0x0E801800), words, q(0xA0A1A2A3F0F1F2F3), a64_uzp1<uint32_t, 2>(N, M));
    KNOWN(three(0x0E805800), words, q(0xA4A5A6A7F4F5F6F7), a64_uzp2<uint32_t, 2>(N, M));
    KNOWN(three(0x4E801800), words, q(0xE0E1E2E3F0F1F2F3, 0xB0B1B2B3A0A1A2A3), a64_uzp1<uint32_t, 4>(N, M));
    KNOWN(three(0x4E805800), words, q(0xE4E5E6E7F4F5F6F7, 0xB4B5B6B7A4A5A6A7), a64_uzp2<uint32_t, 4>(N, M));
    const Operands halves{0, q(0xF6F7F4F5F2F3F0F1, 0xE6E7E4E5E2E3E0E1), q(0xA6A7A4A5A2A3A0A1, 0xB6B7B4B5B2B3B0B1)};
    KNOWN(three(0x0E401800), halves, q(0xA4A5A0A1F4F5F0F1), a64_uzp1<uint16_t, 4>(N, M));
    KNOWN(three(0x0E405800), halves, q(0xA6A7A2A3F6F7F2F3), a64_uzp2<uint16_t, 4>(N, M));
    KNOWN(three(0x4E401800), halves, q(0xE4E5E0E1F4F5F0F1, 0xB4B5B0B1A4A5A0A1), a64_uzp1<uint16_t, 8>(N, M));
    KNOWN(three(0x4E405800), halves, q(0xE6E7E2E3F6F7F2F3, 0xB6B7B2B3A6A7A2A3), a64_uzp2<uint16_t, 8>(N, M));
    const Operands bytes{0, q(0xF7F6F5F4F3F2F1F0, 0xE7E6E5E4E3E2E1E0), q(0xA7A6A5A4A3A2A1A0, 0xB7B6B5B4B3B2B1B0)};
    KNOWN(three(0x0E001800), bytes, q(0xA6A4A2A0F6F4F2F0), a64_uzp1<uint8_t, 8>(N, M));
    KNOWN(three(0x0E005800), bytes, q(0xA7A5A3A1F7F5F3F1), a64_uzp2<uint8_t, 8>(N, M));
    KNOWN(three(0x4E001800), bytes, q(0xE6E4E2E0F6F4F2F0, 0xB6B4B2B0A6A4A2A0), a64_uzp1<uint8_t, 16>(N, M));
    KNOWN(three(0x4E005800), bytes, q(0xE7E5E3E1F7F5F3F1, 0xB7B5B3B1A7A5A3A1), a64_uzp2<uint8_t, 16>(N, M));
}

TEST_CASE(tables) {
    static constexpr U128 kTable[] = {q(0x7766554433221100, 0xFFEEDDCCBBAA9988), ~U128(0), q(0xEEEEEEEEEEEEEEEE, 0xEEEEEEEEEEEEEEEE), q(0xDDDDDDDDDDDDDDDD, 0xDDDDDDDDDDDDDDDD)};
    static constexpr struct { U128 which, looked_up, kept; } kRows[] = {
        {q(0x000102030405FF07, 0x08090A0B0C0D0E0F), q(0x0011223344550077, 0x8899AABBCCDDEEFF), q(0x001122334455FF77, 0x8899AABBCCDDEEFF)},
        {q(0x100011011202FF03, 0x1404150516061707), q(0xFF00FF11FF220033, 0xFF44FF55FF66FF77), q(0xFF00FF11FF22FF33, 0xFF44FF55FF66FF77)},
        {q(0x201000211101FF12, 0x0233231303241404), q(0xEEFF00EEFF1100FF, 0x2200EEFF33EEFF44), q(0xEEFF00EEFF11FFFF, 0x2233EEFF33EEFF44)},
        {q(0x403010004131FF01, 0x4232120243332303), q(0x00DDFF0000DD0011, 0x00DDFF2200DDEE33), q(0x40DDFF0041DDFF11, 0x42DDFF2243DDEE33)},
    };
    const auto lookup = [&](int registers, U128 old, U128 which, bool keeps, bool whole) -> U128 {
        const U128 a = kTable[0], b = kTable[1], e = kTable[2], f = kTable[3];
#define LOOKED_UP(N) (registers == 1 ? keeps ? a64_tbx<N>(old, which, a) : a64_tbl<N>(which, a) : registers == 2 ? keeps ? a64_tbx<N>(old, which, a, b) : a64_tbl<N>(which, a, b) \
                      : registers == 3 ? keeps ? a64_tbx<N>(old, which, a, b, e) : a64_tbl<N>(which, a, b, e) : keeps ? a64_tbx<N>(old, which, a, b, e, f) : a64_tbl<N>(which, a, b, e, f))
        return whole ? LOOKED_UP(16) : LOOKED_UP(8);
#undef LOOKED_UP
    };
    for (int k = 0; k < 4; ++k) for (int form = 0; form < 4; ++form) {
        const bool keeps = form & 1, whole = form & 2;
        State s{};
        s.v[0] = s.v[5] = kRows[k].which;                                   // as there, the numbers stand where the result goes
        for (int r = 0; r < 4; ++r) s.v[1 + r] = kTable[r];
        const U128 all = keeps ? kRows[k].kept : kRows[k].looked_up, wanted = whole ? all : U128(uint64_t(all));
        CHECK(step(0x0E000000 | uint32_t(whole) << 30 | 5 << 16 | uint32_t(k) << 13 | uint32_t(keeps) << 12 | 1 << 5, s));
        CHECK(s.v[0] == wanted);
        CHECK(lookup(k + 1, kRows[k].which, kRows[k].which, keeps, whole) == wanted);
    }
}

TEST_CASE(largest_and_smallest) {
    struct Series { uint32_t size; U128 a, b, smin, umin, smax, umax; };
    static constexpr Series kWhole[] = {
        {2, q(0x7FFFFFFF00000002, 0x7654320901234567), q(0x8000000000000003, 0x76543210F1234567), q(0x8000000000000002, 0x76543209F1234567), q(0x7FFFFFFF00000002, 0x7654320901234567),
         q(0x7FFFFFFF00000003, 0x7654321001234567), q(0x8000000000000003, 0x76543210F1234567)},
        {1, q(0x0123000000027FFE, 0x876401237FFFFFFE), q(0xF123FFFF00037FFF, 0x876501248000FFFF), q(0xF123FFFF00027FFE, 0x876401238000FFFE), q(0x0123000000027FFE, 0x876401237FFFFFFE),
         q(0x0123000000037FFF, 0x876501247FFFFFFF), q(0xF123FFFF00037FFF, 0x876501248000FFFF)},
        {0, q(0x4070F0A0027E7FFE, 0xC2B07E7F00189A12), q(0x4171F1A1037F80FF, 0xC3B18281FF819934), q(0x4070F0A0027E80FE, 0xC2B08281FF819912), q(0x4070F0A0027E7FFE, 0xC2B07E7F00189912),
         q(0x4171F1A1037F7FFF, 0xC3B17E7F00189A34), q(0x4171F1A1037F80FF, 0xC3B18281FF819A34)},
    };
    for (const Series& s : kWhole) for (const Operands& of : {Operands{0, s.a, s.b}, Operands{0, s.b, s.a}}) {
        const uint32_t size = s.size << 22;
#define SERIES(T, U, L)                                                                                                                            \
        KNOWN(three(0x4E206C00 | size), of, s.smin, a64_min<T, L>(N, M));                                                                         \
        KNOWN(three(0x6E206C00 | size), of, s.umin, a64_min<U, L>(N, M));                                                                         \
        KNOWN(three(0x4E206400 | size), of, s.smax, a64_max<T, L>(N, M));                                                                         \
        KNOWN(three(0x6E206400 | size), of, s.umax, a64_max<U, L>(N, M))
        if (s.size == 2) { SERIES(int32_t, uint32_t, 4); }
        else if (s.size == 1) { SERIES(int16_t, uint16_t, 8); }
        else { SERIES(int8_t, uint8_t, 16); }
#undef SERIES
    }
    struct Pairs { uint32_t size; U128 a[2], b[2]; uint64_t smin, umin, smax, umax; U128 whole_smin, whole_umin, whole_smax, whole_umax; };
    static constexpr Pairs kPairs[] = {
        {2, {q(0x0000000300000002, 0xF123456701234567), q(0x0000000200000003, 0x01234567F1234567)}, {q(0x800000007FFFFFFF, 0x7654321076543209), q(0x7FFFFFFF80000000, 0x7654320976543210)},
         0x8000000000000002, 0x7FFFFFFF00000002, 0x7FFFFFFF00000003, 0x8000000000000003, q(0xF123456700000002, 0x7654320980000000), q(0x0123456700000002, 0x765432097FFFFFFF),
         q(0x0123456700000003, 0x765432107FFFFFFF), q(0xF123456700000003, 0x7654321080000000)},
        {1, {q(0x000300027FFF7FFE, 0xF1230123FFFF0000), q(0x000200037FFE7FFF, 0x0123F1230000FFFF)}, {q(0x80007FFFFFFFFFFE, 0x8765876401230124), q(0x7FFF8000FFFEFFFF, 0x8764876501240123)},
         0x8000FFFE00027FFE, 0x7FFFFFFE00027FFE, 0x7FFFFFFF00037FFF, 0x8000FFFF00037FFF, q(0xF123FFFF00027FFE, 0x876401238000FFFE), q(0x0123000000027FFE, 0x876401237FFFFFFE),
         q(0x0123000000037FFF, 0x876501247FFFFFFF), q(0xF123FFFF00037FFF, 0x876501248000FFFF)},
        {0, {q(0x02037F7E807FFFFE, 0x40417071F0F1A0A1), q(0x03027E7F7F80FEFF, 0x41407170F1F0A1A0)}, {q(0xFF008118999A1234, 0xC3C2B1B0827E817F), q(0x00FF18819A993412, 0xC2C3B0B17E827F81)},
         0xFF819912027E80FE, 0x00189912027E7FFE, 0x00189A34037F7FFF, 0xFF819A34037F80FF, q(0x4070F0A0027E80FE, 0xC2B08281FF819912), q(0x4070F0A0027E7FFE, 0xC2B07E7F00189912),
         q(0x4171F1A1037F7FFF, 0xC3B17E7F00189A34), q(0x4171F1A1037F80FF, 0xC3B18281FF819A34)},
    };
    for (const Pairs& s : kPairs) for (int k = 0; k < 2; ++k) {
        const Operands of{0, s.a[k], s.b[k]};
        const uint32_t size = s.size << 22;
#define SERIES(T, U, L)                                                                                                                            \
        KNOWN(three(0x0E20AC00 | size), of, U128(s.smin), a64_minp<T, L / 2>(N, M));                                                                \
        KNOWN(three(0x2E20AC00 | size), of, U128(s.umin), a64_minp<U, L / 2>(N, M));                                                                \
        KNOWN(three(0x0E20A400 | size), of, U128(s.smax), a64_maxp<T, L / 2>(N, M));                                                                \
        KNOWN(three(0x2E20A400 | size), of, U128(s.umax), a64_maxp<U, L / 2>(N, M));                                                                \
        KNOWN(three(0x4E20AC00 | size), of, s.whole_smin, a64_minp<T, L>(N, M));                                                                    \
        KNOWN(three(0x6E20AC00 | size), of, s.whole_umin, a64_minp<U, L>(N, M));                                                                    \
        KNOWN(three(0x4E20A400 | size), of, s.whole_smax, a64_maxp<T, L>(N, M));                                                                    \
        KNOWN(three(0x6E20A400 | size), of, s.whole_umax, a64_maxp<U, L>(N, M))
        if (s.size == 2) { SERIES(int32_t, uint32_t, 4); }
        else if (s.size == 1) { SERIES(int16_t, uint16_t, 8); }
        else { SERIES(int8_t, uint8_t, 16); }
#undef SERIES
    }
}

TEST_CASE(distances_and_sizes) {
    static constexpr U128 kA[] = {q(0x81607E60C4D62034, 0x127FF7003FDB0BA0), q(0x8BBDC4502DD97179, 0xF171966C33F2423B), q(0x57816E27DF8B9293, 0xE1808186495E497A)};
    static constexpr U128 kB[] = {q(0x2916B16F3FABA87D, 0x12807FFF160FFB83), q(0xA749481CE7993994, 0xDADB41FCF65C20E6), q(0x73E6D15C52C92457, 0xFBC90F2A99386D15)};
    for (const bool turned : {false, true}) {
        const auto of = [&](int k) { return turned ? Operands{0, kB[k], kA[k]} : Operands{0, kA[k], kB[k]}; };
        KNOWN(three(0x4E207400), of(0), q(0xA84ACD0F7B2B7849, 0x00FF88012934101D), a64_abd<int8_t, 16>(N, M));
        KNOWN(three(0x4E607400), of(1), q(0x1B8C83CC464037E5, 0x1696AB903D962155), a64_abd<int16_t, 8>(N, M));
        KNOWN(three(0x4EA07400), of(2), q(0x1C656335733D91C4, 0x1A488DA4B025DC65), a64_abd<int32_t, 4>(N, M));
    }
    KNOWN_STOPS(two(0x4E207800), (Operands{0, q(0x2B7FECD677CE8010, 0x9DEA824581CD42FC), 0}), q(0x2B7F142A77327F10, 0x63167E457F334204), a64_qabs<int8_t, 16>(c, N));
    KNOWN_STOPS(two(0x4E607800), (Operands{0, q(0x3D7491148000B0BE, 0x3F0FE281CE500616), 0}), q(0x3D746EEC7FFF4F42, 0x3F0F1D7F31B00616), a64_qabs<int16_t, 8>(c, N));
    KNOWN_STOPS(two(0x4EA07800), (Operands{0, q(0x218630B5BEC18D71, 0x9042167E80000000), 0}), q(0x218630B5413E728F, 0x6FBDE9827FFFFFFF), a64_qabs<int32_t, 4>(c, N));
    KNOWN_STOPS(two(0x4EE07800), (Operands{0, q(0x89C1B48FBC43F53B, 0x8000000000000000), 0}), q(0x763E4B7043BC0AC5, 0x7FFFFFFFFFFFFFFF), a64_qabs<int64_t, 2>(c, N));
    KNOWN(two(0x4E207800), (Operands{0, q(0x2B7FECD677CE0010, 0x9DEA824581CD42FC), 0}), q(0x2B7F142A77320010, 0x63167E457F334204), a64_qabs<int8_t, 16>(c, N));
    KNOWN(two(0x4E607800), (Operands{0, q(0x3D7491140000B0BE, 0x3F0FE281CE500616), 0}), q(0x3D746EEC00004F42, 0x3F0F1D7F31B00616), a64_qabs<int16_t, 8>(c, N));
    KNOWN(two(0x4EA07800), (Operands{0, q(0x218630B5BEC18D71, 0x9042167E00000000), 0}), q(0x218630B5413E728F, 0x6FBDE98200000000), a64_qabs<int32_t, 4>(c, N));
    KNOWN(two(0x4EE07800), (Operands{0, q(0x89C1B48FBC43F53B, 0x05FDD5D671D399E2), 0}), q(0x763E4B7043BC0AC5, 0x05FDD5D671D399E2), a64_qabs<int64_t, 2>(c, N));
    KNOWN_STOPS(three(0x4E60B400), (Operands{0, q(0x7FFF80007FFE8001, 0x7FFF80007FFE8001), q(0x7FFF80007FFE8001, 0x80007FFF80017FFE)}), q(0x7FFE7FFF7FFC7FFE, 0x8001800180028002), a64_qdmulh<int16_t, 8>(c, N, M));
    KNOWN_STOPS(three(0x4EA0B400), (Operands{0, q(0x7FFFFFFF80000000, 0x7FFFFFFF80000000), q(0x7FFFFFFF80000000, 0x800000007FFFFFFF)}), q(0x7FFFFFFE7FFFFFFF, 0x8000000180000001), a64_qdmulh<int32_t, 4>(c, N, M));
    // sqrdmulh v0.2s, v1.2s, v2.s[1]: saturates, whatever becomes of the result
    KNOWN_STOPS(three(0x0FA0D000), (Operands{0, q(0x8000000000000000), q(0x8000000000000000)}), q(0x7FFFFFFF00000000), a64_qrdmulh<int32_t, 2>(c, N, a64_dup_lane<uint32_t>(M, 1)));
}

#define NUMBER(word, operands, wanted, fpcr, ...) KNOWN_ALL(word, operands, wanted, fpcr, Stops::No, __VA_ARGS__)
TEST_CASE(floating_point) {
    NUMBER(three(0x6EA0D400), (Operands{0, q(0xB4858AC77FF39A87, 0x9FCE5E14C4873176), q(0x56D3F085FF890E2B, 0x6E4B0A41801A2D00)}), q(0x56D3F0857FC90E2B, 0x6E4B0A4144873176), 0, a64_fabd<float, 4>(c, N, M));
    NUMBER(two(0x4EA0F800), (Operands{0, q(0xFFBFFFFFFFC00000, 0xFF80000080000000), 0}), q(0x7FBFFFFF7FC00000, 0x7F80000000000000), 0, a64_fabs<float, 4>(N));
    NUMBER(two(0x4EE0F800), (Operands{0, q(0xFFFFFFFFFFFFFFFF, 0x8000000000000000), 0}), q(0x7FFFFFFFFFFFFFFF, 0), 0, a64_fabs<double, 2>(N));
    const Operands singles{0, q(0x7FC0000009503366, 0x000000007F984A37), q(0xC120000000000001, 0x6E4B0A41FFFFFFFF)};
    const Operands doubles{0, q(0x7FC0000009503366, 0x3FF0000000000000), q(0xBFF0000000000000, 0x6E4B0A41FFFFFFFF)}, nan{0, doubles.n, q(0xFFF0000000000000, 0xFFFFFFFFFFFFFFFF)};
    NUMBER(three(0x4EA0F400), singles, q(0x7FC0000000000001, 0x000000007FD84A37), 0, a64_fmin<float, 4>(c, N, M));
    NUMBER(three(0x4EE0F400), doubles, q(0xBFF0000000000000, 0x3FF0000000000000), 0, a64_fmin<double, 2>(c, N, M));
    NUMBER(three(0x4E20F400), singles, q(0x7FC0000009503366, 0x6E4B0A417FD84A37), 0, a64_fmax<float, 4>(c, N, M));
    NUMBER(three(0x4E60F400), doubles, q(0x7FC0000009503366, 0x6E4B0A41FFFFFFFF), 0, a64_fmax<double, 2>(c, N, M));
    NUMBER(three(0x4EA0C400), singles, q(0xC120000000000001, 0x000000007FD84A37), 0, a64_fminnm<float, 4>(c, N, M));
    NUMBER(three(0x4EE0C400), nan, q(0xFFF0000000000000, 0x3FF0000000000000), 0, a64_fminnm<double, 2>(c, N, M));
    NUMBER(three(0x4E20C400), singles, q(0xC120000009503366, 0x6E4B0A417FD84A37), 0, a64_fmaxnm<float, 4>(c, N, M));
    NUMBER(three(0x4E60C400), nan, q(0x7FC0000009503366, 0x3FF0000000000000), 0, a64_fmaxnm<double, 2>(c, N, M));
    NUMBER(three(0x4E20C400), (Operands{0, q(0xB485877C42280000, 0x317285D3B5C8E5D3), q(0xBC48D091C79B271E, 0xFF8000013304C3EF)}), q(0xB485877C42280000, 0xFFC000013304C3EF), 0x01400000, a64_fmaxnm<float, 4>(c, N, M));

    const Operands lanes{q(0x3FF000003FF00000), q(0x3FF000003FF00000, 0x3FF000003FF00000), q(0x3FF0000040000000, 0x4040000040800000)};
    static constexpr U128 kSums[] = {q(0x40B4000040B40000, 0x4070000040700000), q(0x40AC800040AC8000, 0x4061000040610000), q(0x4116000041160000, 0x40F0000040F00000), q(0x40F0000040F00000, 0x40B4000040B40000)};
    static constexpr U128 kProducts[] = {q(0x4070000040700000, 0x4070000040700000), q(0x4061000040610000, 0x4061000040610000), q(0x40F0000040F00000, 0x40F0000040F00000), q(0x40B4000040B40000, 0x40B4000040B40000)};
#define BY_LANE(k)                                                                                                                                 \
    NUMBER(three(0x4F801000 | (k & 1) << 21 | (k >> 1) << 11), lanes, kSums[k], 0, a64_fmla<float, 4>(c, D, N, a64_dup_lane<uint32_t>(M, k)));      \
    NUMBER(three(0x4F809000 | (k & 1) << 21 | (k >> 1) << 11), lanes, kProducts[k], 0, a64_fmul<float, 4>(c, N, a64_dup_lane<uint32_t>(M, k)))
    BY_LANE(0);
    BY_LANE(1);
    BY_LANE(2);
    BY_LANE(3);
#undef BY_LANE
    NUMBER(three(0x4E20CC00), (Operands{q(0x3C9623B17FF80000, 0xBFF0000080000076), q(0x7FF80000FF800000, 0x09503366C1200000), q(0x3FF0000080636D24, 0xBF800000E73A5134)}), q(0x7FF800007FC00000, 0xBFF0000068E8E581), 0x01000000,
           a64_fmla<float, 4>(c, D, N, M));
    NUMBER(three(0x4E20CC00), (Operands{q(0xC79B271EFFF05678, 0xFFC0000080800000), q(0x00636D2400800000, 0x0966320BB26BDDEE), q(0x460E8C84FFF00000, 0x8BA98D2780800002)}), q(0xC79B271E7FC00000, 0x7FC0000080000000), 0x03000000,
           a64_fmla<float, 4>(c, D, N, M));
    NUMBER(two(0x2EA0F800), (Operands{0, q(0x071286FDE8F34A90, 0x837CFFA8BE382F60), 0}), q(0x871286FD68F34A90), 0x01000000, a64_fneg<float, 2>(N));                  // failed to zero upper, says its name there
    NUMBER(two(0x2E207800), (Operands{0, q(0x871286FD68F34A90), 0}), q(0x79EE7A03980DB670), 0x01000000, a64_qneg<int8_t, 8>(c, N));
    NUMBER(three(0x5EA0FC00), (Operands{0, q(0xFC6A0206), q(0xFC6A0206)}), q(0xFF7FFFFF), 0x00400000, a64_v(a64_frsqrts_s(c, a64_s(N), a64_s(M))));
}

TEST_MAIN_BEGIN
    RUN(sums_across);
    RUN(saturating_sums);
    RUN(shifts_by_a_register);
    RUN(moves_of_lanes);
    RUN(tables);
    RUN(largest_and_smallest);
    RUN(distances_and_sizes);
    RUN(floating_point);
TEST_MAIN_END
