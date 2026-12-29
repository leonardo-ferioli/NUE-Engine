// The text that the 64-bit emitter writes for Advanced SIMD: the names and arrangements, where each field of a word goes, and what it says when it refuses one. Registers
// here are the high ones, which the tests that run code do not use.
#include "a64/vector/emitted.hpp"
#include "nue_test.h"

using namespace vector_test;

static void is(uint32_t word, const char* text) {
    const Emitted e = emitted(word);
    CHECK_STR(e.text.c_str(), text);
    if (!e.translated()) { CHECK(!"translated"); std::printf("  %08x: %s\n", word, e.problem.c_str()); }
}
static void refused(uint32_t word, const char* why) {
    const Emitted e = emitted(word);
    const bool said = e.taken && e.problem.find(why) != std::string::npos;
    CHECK(said);
    CHECK(e.text.find("A64_STOP(Unimplemented") != std::string::npos);
    if (!said) std::printf("  %08x: %s: %s\n", word, e.text.c_str(), e.problem.c_str());
}

TEST_CASE(lanes) {
    is(0x0E3F87DD, "c.v[29] = a64_add<uint8_t, 8>(c.v[30], c.v[31]);");                                            // add v29.8b, v30.8b, v31.8b
    is(0x4EFF87DD, "c.v[29] = a64_add<uint64_t, 2>(c.v[30], c.v[31]);");
    is(0x5EFF87DD, "c.v[29] = a64_add<uint64_t, 1>(c.v[30], c.v[31]);");                                            // add d29, d30, d31
    is(0x2E7F87DD, "c.v[29] = a64_sub<uint16_t, 4>(c.v[30], c.v[31]);");
    is(0x4EBF67DD, "c.v[29] = a64_max<int32_t, 4>(c.v[30], c.v[31]);");
    is(0x6EBF97DD, "c.v[29] = a64_mls<uint32_t, 4>(c.v[29], c.v[30], c.v[31]);");
    is(0x4E60ABDD, "c.v[29] = a64_cmgt<int16_t, 8>(0, c.v[30]);");                                                  // cmlt v29.8h, v30.8h, #0
    is(0x4E208BDD, "c.v[29] = a64_cmgt<int8_t, 16>(c.v[30], 0);");
    is(0x5EF1BBDD, "c.v[29] = a64_addp<uint64_t, 1>(c.v[30], c.v[30]);");
    is(0x4E71BBDD, "c.v[29] = a64_addv<uint16_t, 8>(c.v[30]);");
    is(0x2E303BDD, "c.v[29] = a64_addlv<uint8_t, 8>(c.v[30]);");
    is(0x0EA069DD, "c.v[29] = a64_adalp<int32_t, 2>(c.v[29], c.v[14]);");
    is(0x6EA1CBDD, "c.v[29] = a64_ursqrte<4>(c.v[30]);");
}
TEST_CASE(bits_and_numbers) {
    is(0x4E3F1FDD, "c.v[29] = a64_and(c.v[30], c.v[31]);");
    is(0x0E3F1FDD, "c.v[29] = a64_low(a64_and(c.v[30], c.v[31]));");
    is(0x4EBE1FDD, "c.v[29] = c.v[30];");                                                                           // mov v29.16b, v30.16b
    is(0x0EBE1FDD, "c.v[29] = a64_low(c.v[30]);");
    is(0x6E7F1FDD, "c.v[29] = a64_bsl(c.v[29], c.v[30], c.v[31]);");
    is(0x6EBF1FDD, "c.v[29] = a64_bsl(c.v[31], c.v[30], c.v[29]);");                                                // bit
    is(0x6EFF1FDD, "c.v[29] = a64_bsl(c.v[31], c.v[29], c.v[30]);");                                                // bif
    is(0x6F00E41D, "c.v[29] = 0;");                                                                                 // movi v29.2d, #0
    is(0x2F02E55D, "c.v[29] = 0xFF0000FF00FF00ull;");                                                                 // movi d29: a bit for each byte
    is(0x6F05E55D, "c.v[29] = a64_dup<uint64_t, 2>(0xFF00FF00FF00FF00ull);");
    is(0x4F03F61D, "c.v[29] = a64_dup<uint64_t, 2>(0x3F8000003F800000ull);");                                       // fmov v29.4s, #1.0
    is(0x6F03F61D, "c.v[29] = a64_dup<uint64_t, 2>(0x3FF0000000000000ull);");
    is(0x2F07B7FD, "c.v[29] = a64_low(a64_bic(c.v[29], 0xFF00FF00FF00FF00ull));");                                  // bic v29.4h, #255, lsl #8
    is(0x4F0077FD, "c.v[29] = a64_orr(c.v[29], a64_dup<uint64_t, 2>(0x1F0000001F000000ull));");
    is(0x0F00D43D, "c.v[29] = 0x1FFFF0001FFFFull;");                                                                // movi v29.2s, #1, msl #16
    is(0x2F00063D, "c.v[29] = 0xFFFFFFEEFFFFFFEEull;");                                                             // mvni v29.2s, #17
}
TEST_CASE(moves) {
    is(0x0E010FDD, "c.v[29] = a64_dup<uint8_t, 8>(uint8_t(c.x[30]));");
    is(0x4E080FFD, "c.v[29] = a64_dup<uint64_t, 2>(uint64_t(uint64_t(0)));");                                       // from xzr
    is(0x4E1C07DD, "c.v[29] = a64_dup_lane<uint32_t, 4>(c.v[30], 3);");
    is(0x5E1A07DD, "c.v[29] = a64_lane<uint16_t>(c.v[30], 6);");                                                    // mov h29, v30.h[6]
    is(0x6E1E57DD, "c.v[29] = a64_with<uint16_t>(c.v[29], 7, a64_lane<uint16_t>(c.v[30], 5));");
    is(0x4E071FDD, "c.v[29] = a64_with<uint8_t>(c.v[29], 3, uint8_t(c.x[30]));");
    is(0x0E1F3FDD, "c.x[29] = a64_lane<uint8_t>(c.v[30], 15);");                                                    // umov w29, v30.b[15]
    is(0x4E183FDD, "c.x[29] = a64_lane<uint64_t>(c.v[30], 1);");
    is(0x0E0E2FDD, "c.x[29] = uint32_t(int32_t(a64_lane<int16_t>(c.v[30], 3)));");                                  // smov w29, v30.h[3]
    is(0x4E142FDD, "c.x[29] = int64_t(a64_lane<int32_t>(c.v[30], 2));");
    is(0x6E1F6BDD, "c.v[29] = a64_ext<13, 16>(c.v[30], c.v[31]);");
    is(0x0E9F7BDD, "c.v[29] = a64_zip2<uint32_t, 2>(c.v[30], c.v[31]);");
    is(0x2E600BDD, "c.v[29] = a64_rev32<uint16_t, 4>(c.v[30]);");
    is(0x0E1C63DE, "c.v[30] = a64_tbl<8>(c.v[28], c.v[30], c.v[31], c.v[0], c.v[1]);");                             // the list goes on at v0
    is(0x4E1C33DE, "c.v[30] = a64_tbx<16>(c.v[30], c.v[28], c.v[30], c.v[31]);");
}
TEST_CASE(shifts_and_sizes) {
    is(0x4F0907DD, "c.v[29] = a64_shr<int8_t, 16>(c.v[30], 7);");
    is(0x7F4107DD, "c.v[29] = a64_shr<uint64_t, 1>(c.v[30], 63);");
    is(0x6F3057DD, "c.v[29] = a64_sli<uint32_t, 4>(c.v[29], c.v[30], 16);");
    is(0x0F1FA7DD, "c.v[29] = a64_shll<int16_t>(c.v[30], 15);");
    is(0x6F20A7DD, "c.v[29] = a64_shll<uint32_t>(a64_high(c.v[30]), 0);");                                          // uxtl2
    is(0x0F2187DD, "c.v[29] = a64_shrn<uint32_t>(c.v[30], 31);");
    is(0x4F1087DD, "c.v[29] = a64_join(c.v[29], a64_shrn<uint16_t>(c.v[30], 16));");
    is(0x4E612BDD, "c.v[29] = a64_join(c.v[29], a64_xtn<uint16_t>(c.v[30]));");
    is(0x4E3F03DD, "c.v[29] = a64_addl<int8_t>(a64_high(c.v[30]), a64_high(c.v[31]));");
    is(0x4E3F13DD, "c.v[29] = a64_addw<int8_t>(c.v[30], a64_high(c.v[31]));");
    is(0x2EBF83DD, "c.v[29] = a64_mlal<uint32_t>(c.v[29], c.v[30], c.v[31]);");
    is(0x4EFFE3DD, "c.v[29] = a64_pmull64(a64_lane<uint64_t>(c.v[30], 1), a64_lane<uint64_t>(c.v[31], 1));");
    is(0x2EBF43DD, "c.v[29] = a64_raddhn<uint32_t>(c.v[30], c.v[31]);");
}
TEST_CASE(what_stops) {
    is(0x5E3F0FDD, "c.v[29] = a64_qadd<int8_t, 1>(c, c.v[30], c.v[31]);");
    is(0x6E603BDD, "c.v[29] = a64_qadd_other<uint16_t, 8>(c, c.v[29], c.v[30]);");                                  // usqadd
    is(0x7F2A77DD, "c.v[29] = a64_qshl<uint32_t, 1>(c, c.v[30], 10);");
    is(0x5F1997DD, "c.v[29] = a64_qshrn<int16_t, 1>(c, c.v[30], 7);");
    is(0x6F1997DD, "c.v[29] = a64_join(c.v[29], a64_qshrn<uint16_t>(c, c.v[30], 7));");
    is(0x7EA12BDD, "c.v[29] = a64_qxtun<uint32_t, 1>(c, c.v[30]);");
    is(0x4E7FD3DD, "c.v[29] = a64_qdmull<int16_t>(c, a64_high(c.v[30]), a64_high(c.v[31]));");
    is(0x5EBFB7DD, "c.v[29] = a64_qdmulh<int32_t, 1>(c, c.v[30], c.v[31]);");
}
TEST_CASE(by_one_lane) {
    is(0x4F7F8BDD, "c.v[29] = a64_mul<uint16_t, 8>(c.v[30], a64_dup_lane<uint16_t>(c.v[15], 7));");                 // sixteen registers can be named, and v31 is not one of them
    is(0x6FBF0BDD, "c.v[29] = a64_mla<uint32_t, 4>(c.v[29], c.v[30], a64_dup_lane<uint32_t>(c.v[31], 3));");
    is(0x4F9FABDD, "c.v[29] = a64_mull<int32_t>(a64_high(c.v[30]), a64_dup_lane<int32_t>(c.v[31], 2));");
    is(0x5F7FB3DD, "c.v[29] = a64_qdmull<int16_t, 1>(c, c.v[30], a64_dup_lane<int16_t>(c.v[15], 3));");
    is(0x4FDF1BDD, "c.v[29] = a64_fmla<double, 2>(c, c.v[29], c.v[30], a64_dup_lane<uint64_t>(c.v[31], 1));");
    is(0x5FBF53DD, "c.v[29] = a64_v(a64_fmsub_s(c, a64_s(c.v[30]), a64_lane<float>(c.v[31], 1), a64_s(c.v[29])));");
    is(0x7FDF93DD, "c.v[29] = a64_v(a64_fmulx_d(c, a64_d(c.v[30]), a64_lane<double>(c.v[31], 0)));");
}
TEST_CASE(floating_point) {
    is(0x4E7FD7DD, "c.v[29] = a64_fadd<double, 2>(c, c.v[30], c.v[31]);");
    is(0x0E3FCFDD, "c.v[29] = a64_fmla<float, 2>(c, c.v[29], c.v[30], c.v[31]);");
    is(0x7EFFD7DD, "c.v[29] = a64_v(a64_fabd_d(c, a64_d(c.v[30]), a64_d(c.v[31])));");
    is(0x7E70DBDD, "c.v[29] = a64_v(a64_fadd_d(c, a64_lane<double>(c.v[30], 0), a64_lane<double>(c.v[30], 1)));");  // faddp d29, v30.2d
    is(0x5E3FE7DD, "c.v[29] = a64_fcmeq<float, 1>(c, c.v[30], c.v[31]);");
    is(0x6EA0DBDD, "c.v[29] = a64_fcmge<float, 4>(c, 0, c.v[30]);");                                                // fcmle #0
    is(0x6E30FBDD, "c.v[29] = a64_fmaxv(c, c.v[30]);");
    is(0x2EA0FBDD, "c.v[29] = a64_fneg<float, 2>(c.v[30]);");
    is(0x5EE1FBDD, "c.v[29] = a64_v(a64_frecpx_d(c, a64_d(c.v[30])));");
    is(0x6E619BDD, "c.v[29] = a64_frint<double, 2>(c, c.v[30], kA64ByModeExact);");
    is(0x5E21ABDD, "c.v[29] = a64_fcvts_s<32>(c, a64_s(c.v[30]), kA64ToNearest);");
    is(0x7F61FFDD, "c.v[29] = a64_fcvtu_d<64>(c, a64_d(c.v[30]), kA64TowardsZero, 31);");
    is(0x4F3CE7DD, "c.v[29] = a64_scvtf<float, 4>(c, c.v[30], 4);");
    is(0x5E21DBDD, "c.v[29] = a64_v(a64_scvtf_s<32>(c, uint32_t(c.v[30])));");
    is(0x4E217BDD, "c.v[29] = a64_fcvtl_s_h(c, a64_high(c.v[30]));");
    is(0x4E616BDD, "c.v[29] = a64_join(c.v[29], a64_fcvtn_s_d(c, c.v[30]));");
    is(0x2E616BDD, "c.v[29] = a64_fcvtxn_s_d(c, c.v[30]);");
}
TEST_CASE(ciphers) {
    is(0x4E284BDD, "c.v[29] = a64_aese(c.v[29], c.v[30]);");
    is(0x4E287BDD, "c.v[29] = a64_aesimc(c.v[30]);");
    is(0x5E1F03DD, "c.v[29] = a64_sha1c(c.v[29], c.v[30], c.v[31]);");
    is(0x5E280BDD, "c.v[29] = a64_sha1h(c.v[30]);");
    is(0x5E1F53DD, "c.v[29] = a64_sha256h2(c.v[29], c.v[30], c.v[31]);");
}
TEST_CASE(structures) {
    is(0x4C407BDE, "c.v[30] = A64_LOAD128(c.x[30]);");                                                              // ld1 {v30.4s}, [x30]
    is(0x4C9F7FFE, "const uint64_t a = c.x[31]; A64_STORE128(a, c.v[30]); c.x[31] = a + 16;");                      // st1 {v30.2d}, [sp], #16
    is(0x0CDC63DE, "const uint64_t a = c.x[30]; c.v[30] = A64_LOAD64(a); c.v[31] = A64_LOAD64(a + 8); c.v[0] = A64_LOAD64(a + 16); c.x[30] = a + c.x[28];");                           // three registers, by a register
    is(0x4C4083DE, "const uint64_t a = c.x[30]; const auto p = A64_LOAD128(a); const auto q = A64_LOAD128(a + 16); c.v[30] = a64_unzip<uint8_t, 16, 2, 0>(p, q); c.v[31] = a64_unzip<uint8_t, 16, 2, 1>(p, q);");
    is(0x0C0047DE, "const uint64_t a = c.x[30]; const auto p = a64_zip<uint16_t, 3, 0>(c.v[30], c.v[31], c.v[0]); const auto q = a64_zip<uint16_t, 3, 1>(c.v[30], c.v[31], c.v[0]); A64_STORE128(a, p); A64_STORE64(a + 16, q);");
    is(0x4D4093DE, "c.v[30] = a64_with<uint32_t>(c.v[30], 3, A64_LOAD32(c.x[30]));");                               // ld1 {v30.s}[3], [x30]
    is(0x4DBF87DE, "const uint64_t a = c.x[30]; A64_STORE64(a, a64_lane<uint64_t>(c.v[30], 1)); A64_STORE64(a + 8, a64_lane<uint64_t>(c.v[31], 1)); c.x[30] = a + 16;");
    is(0x4D40CBDE, "c.v[30] = a64_dup<uint32_t, 4>(A64_LOAD32(c.x[30]));");
    is(0x0DFFC7DE, "const uint64_t a = c.x[30]; c.v[30] = a64_dup<uint16_t, 4>(A64_LOAD16(a)); c.v[31] = a64_dup<uint16_t, 4>(A64_LOAD16(a + 2)); c.x[30] = a + 4;");                  // ld2r
}
// Instructions of this processor that Dynarmic's table does not have: the emitter knows them by their words, with our rows for them and without.
TEST_CASE(without_rows) {
    const auto unlisted = [](uint32_t word, const char* text) {
        const Emitted e = emitted({0x1000, word, nullptr});
        CHECK(e.translated());
        CHECK_STR(e.text.c_str(), text);
    };
    unlisted(0x5E3F5FDD, "c.v[29] = a64_qrshlv<int8_t, 1>(c, c.v[30], c.v[31]);");                                  // sqrshl b29, b30, b31
    unlisted(0x6EFF5FDD, "c.v[29] = a64_qrshlv<uint64_t, 2>(c, c.v[30], c.v[31]);");
    unlisted(0x5F0B9FDD, "c.v[29] = a64_qrshrn<int8_t, 1>(c, c.v[30], 5);");
    unlisted(0x7F1D9FDD, "c.v[29] = a64_qrshrn<uint16_t, 1>(c, c.v[30], 3);");
    unlisted(0x7F208FDD, "c.v[29] = a64_qrshrun<uint32_t, 1>(c, c.v[30], 32);");
    unlisted(0x5E7FD3DD, "c.v[29] = a64_qdmull<int16_t, 1>(c, c.v[30], c.v[31]);");
    unlisted(0x5EBF93DD, "c.v[29] = a64_qdmlal<int32_t, 1>(c, c.v[29], c.v[30], c.v[31]);");
    unlisted(0x4E7FB3DD, "c.v[29] = a64_qdmlsl<int16_t>(c, c.v[29], a64_high(c.v[30]), a64_high(c.v[31]));");
    unlisted(0x5F7F3BDD, "c.v[29] = a64_qdmlal<int16_t, 1>(c, c.v[29], c.v[30], a64_dup_lane<int16_t>(c.v[15], 7));");
    unlisted(0x0FBF73DD, "c.v[29] = a64_qdmlsl<int32_t>(c, c.v[29], c.v[30], a64_dup_lane<int32_t>(c.v[31], 1));");
}
TEST_CASE(refusals) {
    refused(0x0EE28420, "one lane of 64 bits");                                                                     // add v0.1d
    refused(0x4EE26420, "no lanes of this size");                                                                   // smax v0.2d
    refused(0x5EA28420, "no lanes of this size");                                                                   // add s0
    refused(0x0E62D420, "one lane of 64 bits");                                                                     // fadd v0.1d
    refused(0x4E22B420, "no lanes of this size");                                                                   // sqdmulh v0.16b
    refused(0x4E0007C0, "no lanes of this size");                                                                   // dup without a size
    refused(0x0E080420, "one lane of 64 bits");
    refused(0x0E083C20, "keeps for later");                                                                         // umov w0, v1.d[0]
    refused(0x2E024020, "behind the first operand");                                                                // ext v0.8b, #8
    refused(0x2F00F400, "one lane of 64 bits");                                                                     // fmov v0.1d
    refused(0x0F12E420, "came with ARMv8.2");                                                     // scvtf of halves
    refused(0x4FE29020, "keeps for later");                                                                         // fmul v0.2d by lane L, which is not there
    refused(0x0C408C20, "one lane of 64 bits");                                                                     // ld2 {v0.1d, v1.1d}
    refused(0x0C401020, "keeps for later");
    refused(0x0D404420, "keeps for later");                                                                         // half a lane of 16 bits
    refused(0x4E420C20, "came with ARMv8.2");                                                                       // fmla v0.8h
    refused(0x4E829420, "later processor");                                                                         // sdot
    refused(0xCE000020, "later processor");                                                                         // eor3
}

TEST_MAIN_BEGIN
    RUN(lanes);
    RUN(bits_and_numbers);
    RUN(moves);
    RUN(shifts_and_sizes);
    RUN(what_stops);
    RUN(by_one_lane);
    RUN(floating_point);
    RUN(ciphers);
    RUN(structures);
    RUN(without_rows);
    RUN(refusals);
TEST_MAIN_END
