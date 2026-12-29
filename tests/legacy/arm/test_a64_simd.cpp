// Advanced SIMD without the recompiler: the functions of simd.h and the model of a64/vector/ against answers worked out by hand from the pseudocode of ARM's manual, a few
// of every group and among them the mistakes that other recompilers have made. Dynarmic's answers are in test_a64_simd_dynarmic.cpp; every form with thousands of
// operands, through the recompiler, is in a64/vector/.
#include "a64/vector/known.hpp"

using namespace vector_test;
using namespace nue::legacy::arm;

#define NUMBER(word, operands, wanted, fpcr, ...) KNOWN_ALL(word, operands, wanted, fpcr, Stops::No, __VA_ARGS__)
static constexpr U128 kAll = ~U128(0);

// ---- what others got wrong
TEST_CASE(the_other_half) {
    const Operands of{q(0x1111111111111111, 0x2222222222222222), q(0x3333222211110000, 0x7777666655554444), q(0x0102030405060708, 0x1112131415161718)};
    KNOWN(two(0x4E212800), of, q(0x1111111111111111, 0x7766554433221100), a64_join(D, a64_xtn<uint8_t>(N)));                                       // xtn2 keeps the lower half
    KNOWN(two(0x4E614800), (Operands{of.d, w4(5, 0xFFFFFFFB, 0x7FFF, 0xFFFF8000), 0}), q(0x1111111111111111, 0x80007FFFFFFB0005), a64_join(D, a64_qxtn<int16_t>(c, N)));       // sqxtn2
    KNOWN(two(0x4F0C8400), of, q(0x1111111111111111, 0x7766554433221100), a64_join(D, a64_shrn<uint8_t>(N, 4)));                                   // shrn2
    KNOWN(three(0x4E204000), of, q(0x1111111111111111, 0x88796A5B34251607), a64_join(D, a64_addhn<uint8_t>(N, M)));                                // addhn2
    KNOWN(two(0x4F08A400), (Operands{0, q(0, 0x807F01FF00FE1020), 0}), q(0x0000FFFE00100020, 0xFF80007F0001FFFF), a64_shll<int8_t>(a64_high(N), 0));                         // sshll2 reads the upper one
}
TEST_CASE(sixty_four_bits_clear_the_rest) {
    KNOWN(0x2F0717E0, (Operands{kAll, 0, 0}), q(0xFFFFFF00FFFFFF00), a64_low(a64_bic(D, 0x000000FF000000FFull)));                                  // bic v0.2s, #255
    KNOWN(0x0F0717E0, (Operands{q(0, ~0ull), 0, 0}), q(0x000000FF000000FF), a64_low(a64_orr(D, 0x000000FF000000FFull)));
    KNOWN(0x6F0717E0, (Operands{kAll, 0, 0}), q(0xFFFFFF00FFFFFF00, 0xFFFFFF00FFFFFF00), a64_bic(D, a64_dup<uint64_t, 2>(0x000000FF000000FFull)));
    KNOWN(two(0x2EA0F800), (Operands{kAll, w4(0x3F800000, 0xFFC00001, 1, 2), 0}), w4(0xBF800000, 0x7FC00001, 0, 0), a64_fneg<float, 2>(N));
    KNOWN(three(0x0E201C00), (Operands{kAll, kAll, q(5, 7)}), q(5), a64_low(a64_and(N, M)));
    KNOWN(two(0x5E040400), (Operands{kAll, w4(9, 8, 7, 6), 0}), q(9), a64_lane<uint32_t>(N, 0));                                            // mov s0, v1.s[0]
    KNOWN(three(0x5EE08400), (Operands{kAll, kAll, kAll}), q(0xFFFFFFFFFFFFFFFE), a64_add<uint64_t, 1>(N, M));
}
TEST_CASE(not_the_general_registers) {
    KNOWN(two(0x0E204800), (Operands{0, q(0x3FC0FE017F80FF00), 0}), q(0x0101060600000707), a64_cls<int8_t, 8>(N));                                 // clz and cls count in each lane
    KNOWN(two(0x4E604800), (Operands{0, q(0x0001FFFF7FFF8000, 0x00FFFF0040000000), 0}), q(0x000E000F00000000, 0x000700070000000F), a64_cls<int16_t, 8>(N));
    KNOWN(two(0x2EA04800), (Operands{0, q(0x0000000000010000), 0}), q(0x000000200000000F), a64_clz<uint32_t, 2>(N));
}
TEST_CASE(numbers_that_are_none) {
    const Operands of{0, w4(0x3F800000, 0x7F800001, 0x40000000, 0x7FC00000), w4(0xFF800005, 0x40400000, 0x7FC00001, 0x3F800000)};
    NUMBER(three(0x4E20C400), of, w4(0xFFC00005, 0x7FC00001, 0x40000000, 0x3F800000), 0, a64_fmaxnm<float, 4>(c, N, M));                            // a quiet NaN gives way to a number, one that signals does not
    NUMBER(three(0x4EA0C400), of, w4(0xFFC00005, 0x7FC00001, 0x40000000, 0x3F800000), 0, a64_fminnm<float, 4>(c, N, M));
    NUMBER(three(0x4E20C400), of, w4(0x7FC00000, 0x7FC00000, 0x40000000, 0x3F800000), exact::kDefaultNan, a64_fmaxnm<float, 4>(c, N, M));
    NUMBER(two(0x0E217800), (Operands{0, q(0x7E003C00FC017C01), 0}), w4(0x7FC02000, 0xFFC02000, 0x3F800000, 0x7FC00000), 0, a64_fcvtl_s_h(c, N));    // fcvtl of halves
    NUMBER(two(0x4E217800), (Operands{0, q(0, 0x7BFF00010000FC00), 0}), w4(0xFF800000, 0, 0x33800000, 0x477FE000), 0, a64_fcvtl_s_h(c, a64_high(N)));
}
TEST_CASE(steps_rounded_once) {
    const U128 one = q(0x3F8008003F800800, 0x3F8008003F800800);                                                                                    // 1 + 2^-12: its square needs one bit more than there is
    NUMBER(three(0x4E20FC00), (Operands{0, one, one}), q(0x3F7FDFFF3F7FDFFF, 0x3F7FDFFF3F7FDFFF), 0, a64_frecps<float, 4>(c, N, M));
    const U128 large = q(0x5F8000005F800000);                                                                                                     // 2^64: the square has no exponent, half of it has
    NUMBER(three(0x0EA0FC00), (Operands{0, large, large}), q(0xFF000000FF000000), 0, a64_frsqrts<float, 2>(c, N, M));
    NUMBER(three(0x4E20FC00), (Operands{0, large, large}), w4(0xFF800000, 0xFF800000, 0x40000000, 0x40000000), 0, a64_frecps<float, 4>(c, N, M));
    const Operands infinite{0, w4(0x7F800000, 0, 0xFF800000, 0x7F800000), w4(0, 0x7F800000, 0x80000000, 0xC0000000)};
    NUMBER(three(0x4E20FC00), infinite, w4(0x40000000, 0x40000000, 0x40000000, 0x7F800000), 0, a64_frecps<float, 4>(c, N, M));
    NUMBER(three(0x4EA0FC00), infinite, w4(0x3FC00000, 0x3FC00000, 0x3FC00000, 0x7F800000), 0, a64_frsqrts<float, 4>(c, N, M));
    NUMBER(three(0x4E20DC00), infinite, w4(0x40000000, 0x40000000, 0x40000000, 0xFF800000), 0, a64_fmulx<float, 4>(c, N, M));
    NUMBER(three(0x4E20CC00), (Operands{w4(0xBF801000, 0, 0, 0), one, one}), w4(0x33800000, 0x3F801000, 0x3F801000, 0x3F801000), 0, a64_fmla<float, 4>(c, D, N, M));       // 2^-24 is what a second rounding loses
}
TEST_CASE(products_that_stop_twice) {
    const U128 least = q(0x8000800080008000);
    KNOWN_STOPS(three(0x0E60B000), (Operands{w4(0, 0xFFFFFFFF, 0xFFFFFFFE, 0x7FFFFFFF), least, least}), w4(0x80000001, 0x80000000, 0x80000000, 0), a64_qdmlsl<int16_t>(c, D, N, M));       // the product first, then the difference
    KNOWN_STOPS(three(0x0E609000), (Operands{w4(0x80000000, 0xFFFFFFFF, 1, 0), least, least}), w4(0xFFFFFFFF, 0x7FFFFFFE, 0x7FFFFFFF, 0x7FFFFFFF), a64_qdmlal<int16_t>(c, D, N, M));
    KNOWN_STOPS(three(0x0E60D000), (Operands{0, q(0x7FFF80007FFF8000), q(0x7FFF7FFF80008000)}), w4(0x7FFFFFFF, 0x80010000, 0x80010000, 0x7FFE0002), a64_qdmull<int16_t>(c, N, M));
    KNOWN(three(0x4EA0D000), (Operands{0, w4(0x80000000, 0x80000000, 3, 0xFFFFFFFF), w4(0x80000000, 0x80000000, 5, 0x80000000)}), q(30, 0x100000000), a64_qdmull<int32_t>(c, a64_high(N), a64_high(M)));      // the lower half has no say
    KNOWN(three(0x5E60D000), (Operands{kAll, q(0x8000800080000002), q(0x8000800080008000)}), q(0xFFFE0000), a64_qdmull<int16_t, 1>(c, N, M));                                                                  // nor the other lanes in a scalar form
    KNOWN(three(0x0E609000), (Operands{w4(0xDDB0F7FF, 5, 0, 0x80000000), q(0x00010002FFFF0ADD), q(0x000100030002EB00)}), w4(0xDBE8B5FF, 1, 12, 0x80000002), a64_qdmlal<int16_t>(c, D, N, M));    // below 0
    KNOWN_STOPS(three(0x5E609000), (Operands{q(0x7FFFFFFF), q(1), q(1)}), q(0x7FFFFFFF), a64_qdmlal<int16_t, 1>(c, D, N, M));
}

// ---- the groups, one after the other
TEST_CASE(arithmetic) {
    const Operands of{q(0x0A0A0A0A0A0A0A0A), q(0x000580807FFF7F01), q(0x010280FF80FE7F02)};
    KNOWN(three(0x0E200400), of, q(0x000380BFFFFE7F01), a64_hadd<int8_t, 8>(N, M));                                                                // halves of sums, which have a bit more
    KNOWN(three(0x2E200400), of, q(0x000380BF7FFE7F01), a64_hadd<uint8_t, 8>(N, M));
    KNOWN(three(0x0E201400), of, q(0x010480C000FF7F02), a64_rhadd<int8_t, 8>(N, M));
    KNOWN(three(0x2E201400), of, q(0x010480C080FF7F02), a64_rhadd<uint8_t, 8>(N, M));
    KNOWN(three(0x0E202400), of, q(0xFF0100C07F0000FF), a64_hsub<int8_t, 8>(N, M));
    KNOWN(three(0x2E202400), of, q(0xFF0100C0FF0000FF), a64_hsub<uint8_t, 8>(N, M));
    KNOWN(three(0x0E207400), of, q(0x0103007FFF010001), a64_abd<int8_t, 8>(N, M));
    KNOWN(three(0x2E207400), of, q(0x0103007F01010001), a64_abd<uint8_t, 8>(N, M));
    KNOWN(three(0x0E207C00), of, q(0x0B0D0A89090B0A0B), a64_aba<int8_t, 8>(D, N, M));
    KNOWN(three(0x0E209C00), of, q(0x000A008080020102), a64_mul<uint8_t, 8>(N, M));
    KNOWN(three(0x0E209400), of, q(0x0A140A8A8A0C0B0C), a64_mla<uint8_t, 8>(D, N, M));
    KNOWN(three(0x2E209400), of, q(0x0A000A8A8A080908), a64_mls<uint8_t, 8>(D, N, M));
    KNOWN(two(0x0E20B800), of, q(0x000580807F017F01), a64_abs<int8_t, 8>(N));                                                                      // -128 stays
    KNOWN(two(0x2E20B800), of, q(0x00FB8080810181FF), a64_neg<uint8_t, 8>(N));
    KNOWN(three(0x2E209C00), (Operands{0, q(0xFF030280), q(0xFF070302)}), q(0x55090600), a64_pmul<uint8_t, 8>(N, M));                              // 3 * 7 is 9 without carries
    KNOWN(three(0x0E20BC00), (Operands{0, q(0x0807060504030201), q(0xFFFF80807F7F0102)}), q(0xFE00FE030F0B0703), a64_addp<uint8_t, 8>(N, M));
    KNOWN(two(0x0E206800), (Operands{q(1), q(0x80807F7FFFFF0102), 0}), q(0xFF0000FEFFFE0004), a64_adalp<int8_t, 8>(D, N));
    KNOWN(two(0x5EF1B800), (Operands{kAll, q(3, ~0ull), 0}), q(2), a64_addp<uint64_t, 1>(N, N));                                          // addp d0, v1.2d
    KNOWN(two(0x0E30A800), of, q(0x7F), a64_maxv<int8_t, 8>(N));
    KNOWN(two(0x2E30A800), of, q(0xFF), a64_maxv<uint8_t, 8>(N));
    KNOWN(two(0x4E31A800), (Operands{0, q(0x0101010101010101, 0x01010180017F0101), 0}), q(0x80), a64_minv<int8_t, 16>(N));
}
TEST_CASE(comparisons_and_bits) {
    const Operands of{q(0xF0F0F0F0F0F0F0F0), q(0x00FF807F01028055), q(0x0001807F020180AA)};
    KNOWN(three(0x2E208C00), of, q(0xFF00FFFF0000FF00), a64_cmeq<uint8_t, 8>(N, M));
    KNOWN(three(0x0E203400), of, q(0x0000000000FF00FF), a64_cmgt<int8_t, 8>(N, M));
    KNOWN(three(0x2E203400), of, q(0x00FF000000FF0000), a64_cmgt<uint8_t, 8>(N, M));                                                               // cmhi
    KNOWN(three(0x0E203C00), of, q(0xFF00FFFF00FFFFFF), a64_cmge<int8_t, 8>(N, M));
    KNOWN(three(0x2E203C00), of, q(0xFFFFFFFF00FFFF00), a64_cmge<uint8_t, 8>(N, M));
    KNOWN(three(0x0E208C00), of, q(0x00FFFFFF0000FF00), a64_cmtst<uint8_t, 8>(N, M));
    KNOWN(two(0x0E20A800), of, q(0x00FFFF000000FF00), a64_cmgt<int8_t, 8>(0, N));                                                                  // cmlt #0
    KNOWN(two(0x2E209800), of, q(0xFFFFFF000000FF00), a64_cmge<int8_t, 8>(0, N));                                                                  // cmle #0
    KNOWN(three(0x2E601C00), of, q(0x00F1807F0201805A), a64_low(a64_bsl(D, N, M)));
    KNOWN(three(0x2EA01C00), of, q(0xF0F1F0FFF0F0F050), a64_low(a64_bsl(M, N, D)));                                                                // bit: where m has ones, n
    KNOWN(three(0x2EE01C00), of, q(0x00FE8070010280F5), a64_low(a64_bsl(M, D, N)));                                                                // bif: where it has none
    KNOWN(three(0x0EE01C00), of, q(0xFFFFFFFFFDFEFF55), a64_low(a64_orn(N, M)));
    KNOWN(three(0x0E601C00), of, q(0x00FE000001020055), a64_low(a64_bic(N, M)));
    KNOWN(two(0x2E605800), of, q(0x00FF01FE804001AA), a64_rbit<8>(N));
    KNOWN(two(0x0E205800), of, q(0x0008010701010104), a64_cnt<8>(N));
    KNOWN(two(0x2E205800), of, q(0xFF007F80FEFD7FAA), a64_low(a64_not(N)));
}
TEST_CASE(moves) {
    const Operands of{q(0x1111111111111111, 0x2222222222222222), q(0x0706050403020100, 0x0F0E0D0C0B0A0908), q(0x1716151413121110, 0x1F1E1D1C1B1A1918)};
    KNOWN(three(0x2E001800), of, q(0x1211100706050403), a64_ext<3, 8>(N, M));
    KNOWN(three(0x6E005800), of, q(0x1211100F0E0D0C0B, 0x1A19181716151413), a64_ext<11, 16>(N, M));
    KNOWN(two(0x4E200800), of, q(0x0001020304050607, 0x08090A0B0C0D0E0F), a64_rev64<uint8_t, 16>(N));
    KNOWN(two(0x4E600800), of, q(0x0100030205040706, 0x09080B0A0D0C0F0E), a64_rev64<uint16_t, 8>(N));
    KNOWN(two(0x6E200800), of, q(0x0405060700010203, 0x0C0D0E0F08090A0B), a64_rev32<uint8_t, 16>(N));
    KNOWN(two(0x4E201800), of, q(0x0607040502030001, 0x0E0F0C0D0A0B0809), a64_rev16<uint8_t, 16>(N));
    KNOWN(three(0x0E003800), of, q(0x1303120211011000), a64_zip1<uint8_t, 8>(N, M));
    KNOWN(three(0x0E007800), of, q(0x1707160615051404), a64_zip2<uint8_t, 8>(N, M));
    KNOWN(three(0x4E807800), of, q(0x1B1A19180B0A0908, 0x1F1E1D1C0F0E0D0C), a64_zip2<uint32_t, 4>(N, M));
    KNOWN(three(0x4E402800), of, q(0x1514050411100100, 0x1D1C0D0C19180908), a64_trn1<uint16_t, 8>(N, M));
    KNOWN(three(0x4E406800), of, q(0x1716070613120302, 0x1F1E0F0E1B1A0B0A), a64_trn2<uint16_t, 8>(N, M));
    KNOWN(two(0x6E0C0400), of, q(0x0302010011111111, 0x2222222222222222), a64_with<uint32_t>(D, 1, a64_lane<uint32_t>(N, 0)));                      // mov v0.s[1], v1.s[0]
    KNOWN(two(0x6E0C2400), of, q(0x0706050411111111, 0x2222222222222222), a64_with<uint32_t>(D, 1, a64_lane<uint32_t>(N, 1)));                      // mov v0.s[1], v1.s[1]
}
TEST_CASE(shifts) {
    const Operands of{q(0xABABABABABABABAB), q(0xCD00FF817F80017E), 0};
    KNOWN(two(0x0F080400), of, q(0xFF00FFFF00FF0000), a64_shr<int8_t, 8>(N, 8));                                                                   // by a whole lane: its sign
    KNOWN(two(0x2F080400), of, q(0), a64_shr<uint8_t, 8>(N, 8));
    KNOWN(two(0x0F082400), of, q(0), a64_rshr<int8_t, 8>(N, 8));
    KNOWN(two(0x2F082400), of, q(0x0100010100010000), a64_rshr<uint8_t, 8>(N, 8));
    KNOWN(two(0x0F0F2400), of, q(0xE70000C140C0013F), a64_rshr<int8_t, 8>(N, 1));
    KNOWN(two(0x0F0F1400), of, q(0x91ABAA6BEA6BABEA), a64_sra<int8_t, 8>(D, N, 1));
    KNOWN(two(0x2F0F3400), of, q(0x12AB2BECEBEBACEA), a64_rsra<uint8_t, 8>(D, N, 1));
    KNOWN(two(0x2F084400), of, q(0xABABABABABABABAB), a64_sri<uint8_t, 8>(D, N, 8));
    KNOWN(two(0x2F0C4400), of, q(0xACA0AFA8A7A8A0A7), a64_sri<uint8_t, 8>(D, N, 4));
    KNOWN(two(0x2F0C5400), of, q(0xDB0BFB1BFB0B1BEB), a64_sli<uint8_t, 8>(D, N, 4));
    KNOWN(two(0x0F0C5400), of, q(0xD000F010F00010E0), a64_shl<uint8_t, 8>(N, 4));
    KNOWN(two(0x5F400400), (Operands{kAll, q(1ull << 63, ~0ull), 0}), q(~0ull), a64_shr<int64_t, 1>(N, 64));
    KNOWN(two(0x2F08A400), of, q(0x007F00800001007E, 0x00CD000000FF0081), a64_shll<uint8_t>(N, 0));
    KNOWN(two(0x2E213800), of, q(0x7F00800001007E00, 0xCD000000FF008100), a64_shll<uint8_t>(N, 8));
    KNOWN(three(0x0E205400), (Operands{0, q(0x7F80FF0180400201), q(0xF8F9FFFF01028007)}), q(0x00FF000100000080), a64_rshlv<int8_t, 8>(N, M));
}
TEST_CASE(wide_and_narrow) {
    const Operands of{q(0x0000000100000001, 0x0000000100000001), q(0x80017FFF0002FFFF), q(0x80017FFF00030001)};
    KNOWN(three(0x0E600000), of, w4(0, 5, 0xFFFE, 0xFFFF0002), a64_addl<int16_t>(N, M));
    KNOWN(three(0x2E600000), of, w4(0x10000, 5, 0xFFFE, 0x10002), a64_addl<uint16_t>(N, M));
    KNOWN(three(0x0E602000), of, w4(0xFFFFFFFE, 0xFFFFFFFF, 0, 0), a64_subl<int16_t>(N, M));
    KNOWN(three(0x2E607000), of, w4(0xFFFE, 1, 0, 0), a64_abdl<uint16_t>(N, M));
    KNOWN(three(0x0E607000), of, w4(2, 1, 0, 0), a64_abdl<int16_t>(N, M));
    KNOWN(three(0x0E605000), of, w4(3, 2, 1, 1), a64_abal<int16_t>(D, N, M));
    KNOWN(three(0x0E60C000), of, w4(0xFFFFFFFF, 6, 0x3FFF0001, 0x3FFF0001), a64_mull<int16_t>(N, M));
    KNOWN(three(0x2E608000), of, w4(0x10000, 7, 0x3FFF0002, 0x40010002), a64_mlal<uint16_t>(D, N, M));
    KNOWN(three(0x0E60A000), of, w4(2, 0xFFFFFFFB, 0xC0010000, 0xC0010000), a64_mlsl<int16_t>(D, N, M));
    KNOWN(three(0x0E601000), (Operands{0, w4(1, 2, 3, 4), of.m}), w4(2, 5, 0x8002, 0xFFFF8005), a64_addw<int16_t>(N, M));
    KNOWN(three(0x2E603000), (Operands{0, w4(1, 2, 3, 4), of.m}), w4(0, 0xFFFFFFFF, 0xFFFF8004, 0xFFFF8003), a64_subw<uint16_t>(N, M));
    const Operands sums{0, q(0x00FF007FFFFF1234, 0), q(0x0001000100010000, 0)};
    KNOWN(three(0x0E204000), sums, q(0x01000012), a64_addhn<uint8_t>(N, M));                                                                       // the upper half of what remains of the sum
    KNOWN(three(0x2E204000), sums, q(0x01010012), a64_raddhn<uint8_t>(N, M));
    KNOWN(three(0x0E206000), sums, q(0x0000FF12), a64_subhn<uint8_t>(N, M));
    KNOWN(three(0x2E206000), sums, q(0x01000012), a64_rsubhn<uint8_t>(N, M));
    KNOWN(two(0x0F0C8C00), (Operands{0, q(0x0FF80FF700180007, 0), 0}), q(0x00FF0200), a64_rshrn<uint8_t>(N, 4));
    KNOWN(three(0x0E20E000), (Operands{0, q(0xFF), q(0xFF)}), q(0x5555), a64_pmull(N, M));
    KNOWN(three(0x0EE0E000), (Operands{0, q(~0ull, 5), q(~0ull, 9)}), q(0x5555555555555555, 0x5555555555555555), a64_pmull64(uint64_t(N), uint64_t(M)));
    KNOWN(three(0x4EE0E000), (Operands{0, q(5, 0x8000000000000001), q(9, 0x8000000000000003)}), q(3, 0x4000000000000001), a64_pmull64(uint64_t(N >> 64), uint64_t(M >> 64)));
}
TEST_CASE(saturation) {
    KNOWN_STOPS(two(0x0E203800), (Operands{q(0x7F0080FF), q(0x01FF01FF), 0}), q(0x7F7F817F), a64_qadd_other<int8_t, 8>(c, D, N));                // suqadd: a number without a sign is added
    KNOWN_STOPS(two(0x2E203800), (Operands{q(0xFF0180FF), q(0x01FE7F80), 0}), q(0xFF00FF7F), a64_qadd_other<uint8_t, 8>(c, D, N));                                                // usqadd: one with a sign
    KNOWN_STOPS(two(0x2E207800), (Operands{0, q(0x80), 0}), q(0x7F), a64_qneg<int8_t, 8>(c, N));
    KNOWN(two(0x5E207800), (Operands{kAll, q(0x8001), 0}), q(1), a64_qabs<int8_t, 1>(c, N));                                                       // the 0x80 beside it does not count
    KNOWN_STOPS(two(0x0F0A7400), (Operands{0, q(0x1F20E0DF), 0}), q(0x7C7F8080), a64_qshl<int8_t, 8>(c, N, 2));
    KNOWN_STOPS(two(0x2F0A7400), (Operands{0, q(0x3F40FF00), 0}), q(0xFCFFFF00), a64_qshl<uint8_t, 8>(c, N, 2));
    KNOWN_STOPS(two(0x2F0A6400), (Operands{0, q(0x3F40FF00), 0}), q(0xFCFF0000), a64_qshlu<uint8_t, 8>(c, N, 2));                                  // what is below 0 becomes 0
    KNOWN_STOPS(three(0x0E204C00), (Operands{0, q(0x00FF01FF0140C0F0), q(0x0808080980010182)}), q(0x00807F80007F80FF), a64_qshlv<int8_t, 8>(c, N, M));
    KNOWN_STOPS(two(0x0E214800), (Operands{0, q(0x0080007FFF7FFF80), 0}), q(0x7F7F8080), a64_qxtn<int8_t>(c, N));
    KNOWN_STOPS(two(0x2E214800), (Operands{0, q(0x010000FF00000001), 0}), q(0xFFFF0001), a64_qxtn<uint8_t>(c, N));
    KNOWN_STOPS(two(0x2E212800), (Operands{0, q(0x010000FF0000FFFF), 0}), q(0xFFFF0000), a64_qxtun<uint8_t>(c, N));
    KNOWN_STOPS(two(0x0F0C9C00), (Operands{0, q(0x07F807F7F808F7F7), 0}), q(0x7F7F8180), a64_qrshrn<int8_t>(c, N, 4));
    KNOWN_STOPS(two(0x2F0C8400), (Operands{0, q(0x10000FFFFFFF000F), 0}), q(0xFFFF0000), a64_qshrun<uint8_t>(c, N, 4));
    KNOWN(two(0x5F0C9400), (Operands{kAll, q(0x7FFF0010), 0}), q(1), a64_qshrn<int8_t, 1>(c, N, 4));
    KNOWN_STOPS(three(0x2E60B400), (Operands{0, q(0x8000400040007FFF), q(0x8000000100007FFF)}), q(0x7FFF000100007FFE), a64_qrdmulh<int16_t, 4>(c, N, M));
}
TEST_CASE(floating_point) {
    const Operands of{w4(0x3F800000, 0x40000000, 0x40400000, 0x40800000), w4(0x3F800000, 0xC0000000, 0x80000000, 0x7FC00000), w4(0x3F800000, 0x40000000, 0, 0x3F800000)};
    NUMBER(three(0x4E20E400), of, w4(~0u, 0, ~0u, 0), 0, a64_fcmeq<float, 4>(c, N, M));                                                            // -0 is 0, and NaN is nothing
    NUMBER(three(0x6E20EC00), of, w4(~0u, ~0u, ~0u, 0), 0, a64_facge<float, 4>(c, N, M));
    NUMBER(three(0x6EA0E400), of, w4(0, 0, 0, 0), 0, a64_fcmgt<float, 4>(c, N, M));
    NUMBER(two(0x4EA0E800), of, w4(0, ~0u, 0, 0), 0, a64_fcmgt<float, 4>(c, 0, N));                                                                // fcmlt #0
    NUMBER(three(0x7E20E400), of, q(0xFFFFFFFF), 0, a64_fcmge<float, 1>(c, N, M));
    NUMBER(two(0x7E30D800), of, q(0xBF800000), 0, a64_v(a64_fadd_s(c, a64_lane<float>(N, 0), a64_lane<float>(N, 1))));                              // faddp s0, v1.2s
    NUMBER(three(0x6E20D400), (Operands{0, of.d, of.d}), w4(0x40400000, 0x40E00000, 0x40400000, 0x40E00000), 0, a64_faddp<float, 4>(c, N, M));
    NUMBER(two(0x6E30F800), (Operands{0, of.d, 0}), q(0x40800000), 0, a64_fmaxv(c, N));
    NUMBER(two(0x6EB0C800), (Operands{0, of.n, 0}), q(0xC0000000), 0, a64_fminnmv(c, N));
    NUMBER(two(0x6EA1F800), (Operands{0, w4(0x40800000, 0xBF800000, 0x80000000, 0x7F800000), 0}), w4(0x40000000, 0x7FC00000, 0x80000000, 0x7F800000), 0, a64_fsqrt<float, 4>(c, N));
    NUMBER(two(0x4EA1C800), (Operands{0, w4(0x80000000, 0x7FFFFFFF, 0xFFFFFFFF, 0), 0}), w4(0xFF800000, 0xFFFFFFFF, 0x80000000, 0xFFFFFFFF), 0, a64_urecpe<4>(N));
    NUMBER(two(0x6EA1C800), (Operands{0, w4(0x40000000, 0x3FFFFFFF, 0xFFFFFFFF, 0), 0}), w4(0xFF800000, 0xFFFFFFFF, 0x80000000, 0xFFFFFFFF), 0, a64_ursqrte<4>(N));
    NUMBER(two(0x4EA1D800), (Operands{0, w4(0x3F800000, 0, 0x7F800000, 0x80000000), 0}), w4(0x3F7F8000, 0x7F800000, 0, 0xFF800000), 0, a64_frecpe<float, 4>(c, N));
    NUMBER(two(0x6EA1D800), (Operands{0, w4(0x3F800000, 0x40800000, 0xBF800000, 0x80000000), 0}), w4(0x3F7F8000, 0x3EFF8000, 0x7FC00000, 0xFF800000), 0, a64_frsqrte<float, 4>(c, N));
    NUMBER(two(0x5EA1F800), (Operands{kAll, q(0x3F800000), 0}), q(0x40000000), 0, a64_v(a64_frecpx_s(c, a64_s(N))));
}
TEST_CASE(conversions) {
    NUMBER(two(0x4F3CE400), (Operands{0, w4(16, uint32_t(-8), 1, 0x7FFFFFFF), 0}), w4(0x3F800000, 0xBF000000, 0x3D800000, 0x4D000000), 0, a64_scvtf<float, 4>(c, N, 4));            // four bits behind the point
    NUMBER(two(0x6F3CE400), (Operands{0, w4(16, uint32_t(-8), 1, 0x7FFFFFFF), 0}), w4(0x3F800000, 0x4D800000, 0x3D800000, 0x4D000000), 0, a64_ucvtf<float, 4>(c, N, 4));
    NUMBER(two(0x4F3CFC00), (Operands{0, w4(0x3F800000, 0xBF000000, 0x3D7FFFFF, 0x7FC00000), 0}), w4(16, uint32_t(-8), 0, 0), 0, a64_fcvts<float, 4>(c, N, kA64TowardsZero, 4));
    const Operands of{0, w4(0x7FC00000, 0x4F32D05E, 0xCF32D05E, 0xBFC00000), 0};                                                                   // NaN, 3e9, -3e9, -1.5
    NUMBER(two(0x4EA1B800), of, w4(0, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF), 0, a64_fcvts<float, 4>(c, N, kA64TowardsZero));
    NUMBER(two(0x6EA1B800), of, w4(0, 0xB2D05E00, 0, 0), 0, a64_fcvtu<float, 4>(c, N, kA64TowardsZero));
    NUMBER(two(0x4E21A800), of, w4(0, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE), 0, a64_fcvts<float, 4>(c, N, kA64ToNearest));
    const Operands halves{0, w4(0x40200000, 0xC0200000, 0xBF000000, 0x3FC00000), 0};                                                               // 2.5, -2.5, -0.5, 1.5
    NUMBER(two(0x4E218800), halves, w4(0x40000000, 0xC0000000, 0x80000000, 0x40000000), 0, a64_frint<float, 4>(c, N, kA64ToNearest));
    NUMBER(two(0x6E218800), halves, w4(0x40400000, 0xC0400000, 0xBF800000, 0x40000000), 0, a64_frint<float, 4>(c, N, kA64Away));
    NUMBER(two(0x6EA19800), halves, w4(0x40400000, 0xC0000000, 0x80000000, 0x40000000), 1u << 22, a64_frint<float, 4>(c, N, kA64ByMode));           // frinti, as FPCR says: up
    const Operands doubles{q(5, 6), q(0x3FF0000004000000, 0xBFF0000000000000), 0};                                                                 // 1 + 2^-26, -1
    NUMBER(two(0x0E616800), doubles, w4(0x3F800000, 0xBF800000, 0, 0), 0, a64_fcvtn_s_d(c, N));
    NUMBER(two(0x2E616800), doubles, w4(0x3F800001, 0xBF800000, 0, 0), 0, a64_fcvtxn_s_d(c, N));                                                   // to the odd neighbour
    NUMBER(two(0x6E616800), doubles, q(5, 0xBF8000003F800001), 0, a64_join(D, a64_fcvtxn_s_d(c, N)));
    NUMBER(two(0x7E616800), doubles, q(0x3F800001), 0, a64_v(a64_fcvtx_s_d(c, a64_d(N))));
    NUMBER(two(0x0E617800), (Operands{0, w4(0x3F800001, 0x7F800000, 1, 2), 0}), q(0x3FF0000020000000, 0x7FF0000000000000), 0, a64_fcvtl_d_s(c, N));
}

// ---- ciphers: the examples of the standards. The first byte is the lowest
static U128 bytes(const char* digits) {
    U128 r = 0;
    for (int i = 0; i < 32; ++i) { const char d = digits[i]; r |= U128(uint32_t(d <= '9' ? d - '0' : d - 'a' + 10)) << (i / 2 * 8 + (i & 1 ? 0 : 4)); }
    return r;
}
TEST_CASE(ciphers) {
    // FIPS 197, appendix B: the first round, and back.
    const U128 text = bytes("3243f6a8885a308d313198a2e0370734"), key = bytes("2b7e151628aed2a6abf7158809cf4f3c"), moved = bytes("d4bf5d30e0b452aeb84111f11e2798e5"), mixed = bytes("046681e5e0cb199a48f8d37a2806264c");
    KNOWN(two(0x4E284800), (Operands{text, key, 0}), moved, a64_aese(D, N));
    KNOWN(two(0x4E286800), (Operands{0, moved, 0}), mixed, a64_aesmc(N));
    KNOWN(two(0x4E287800), (Operands{0, mixed, 0}), moved, a64_aesimc(N));
    KNOWN(two(0x4E285800), (Operands{moved, 0, 0}), text ^ key, a64_aesd(D, N));
    // FIPS 180-4: steps of the hashes of a message whose words are all different, taken out of a whole calculation that gives the right hash.
    KNOWN(three(0x5E000000), (Operands{w4(0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476), 0xC3D2E1F0, w4(0x9BC4BCDD, 0x9FC8C0E1, 0xA3CCC4E5, 0xA7D0C8E9)}), w4(0x5244AA3A, 0xF2AB74DC, 0x72B4A4D4, 0xF83DB6FD), a64_sha1c(D, N, M));
    KNOWN(three(0x5E001000), (Operands{w4(0x0668CFD4, 0x99F7FB63, 0x0BCA12E1, 0xE0AB2F2E), 0x48F2E400, w4(0xB62736DA, 0xAE0F1FE2, 0xB4233692, 0x6DC4D0B3)}), w4(0x2939ABBD, 0x17B8D328, 0x14FD3CF1, 0x8FB2B701), a64_sha1p(D, N, M));
    KNOWN(three(0x5E002000), (Operands{w4(0x4CB77D24, 0x8AEADDFA, 0x6C8766EB, 0x448919C5), 0xEA4BF560, w4(0xC6C2FC60, 0xA8A5DC28, 0x0E5ED51A, 0xF5769343)}), w4(0x012C71DC, 0x722EB13E, 0x7AC93CFB, 0x25227D0D), a64_sha1m(D, N, M));
    KNOWN(two(0x5E280800), (Operands{kAll, w4(0x67452301, 1, 2, 3), 0}), U128(0x59D148C0), a64_sha1h(N));
    const U128 w0 = w4(0x41424344, 0x45464748, 0x494A4B4C, 0x4D4E4F50), words_4 = w4(0x51525354, 0x55565758, 0x595A5B5C, 0x5D5E5F60), words_8 = w4(0x61626364, 0x65666768, 0x696A6B6C, 0x6D6E6F70), last = w4(0x71727374, 0x75767780, 0, 0x1B8);
    const U128 half_done = w4(0x696A6B6C, 0x6D6E6F70, 0x71727374, 0x75767778);
    KNOWN(three(0x5E003000), (Operands{w0, words_4, words_8}), half_done, a64_sha1su0(D, N, M));
    KNOWN(two(0x5E281800), (Operands{half_done, last, 0}), w4(0x383839D8, 0xDADCDEE0, 0xE2E4E598, 0x9A9C9D40), a64_sha1su1(D, N));
    const U128 first = w4(0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A), second = w4(0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19), added = w4(0x83CC72DC, 0xB67D8BD9, 0xFF0B471B, 0x37042AF5);
    KNOWN(three(0x5E004000), (Operands{first, second, added}), w4(0x9804E83B, 0x4315F4E1, 0xBDF3537C, 0x3D4ACB91), a64_sha256h(D, N, M));
    KNOWN(three(0x5E005000), (Operands{second, first, added}), w4(0x249E1A16, 0x475D163F, 0x86213C22, 0xDA0A25E6), a64_sha256h2(D, N, M));
    const U128 begun = w4(0x4B32987A, 0x48AF16F5, 0x84319173, 0x83AC49E8);
    KNOWN(two(0x5E282800), (Operands{w0, words_4, 0}), begun, a64_sha256su0(D, N));
    KNOWN(three(0x5E006000), (Operands{begun, words_8, last}), w4(0xB098FFE2, 0xB3048261, 0x51C12943, 0xC66EEC1E), a64_sha256su1(D, N, M));
}

TEST_MAIN_BEGIN
    RUN(the_other_half);
    RUN(sixty_four_bits_clear_the_rest);
    RUN(not_the_general_registers);
    RUN(numbers_that_are_none);
    RUN(steps_rounded_once);
    RUN(products_that_stop_twice);
    RUN(arithmetic);
    RUN(comparisons_and_bits);
    RUN(moves);
    RUN(shifts);
    RUN(wide_and_narrow);
    RUN(saturation);
    RUN(floating_point);
    RUN(conversions);
    RUN(ciphers);
TEST_MAIN_END
