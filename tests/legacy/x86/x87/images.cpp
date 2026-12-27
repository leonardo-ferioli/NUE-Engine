// The images of fnstenv, fnsave and fxsave byte by byte, and back.
#include "unit.hpp"

using namespace x87_test;

static uint16_t at16(const uint8_t* image, unsigned at) { return x87_word(image, at); }
static uint32_t at32(const uint8_t* image, unsigned at) { uint32_t v; std::memcpy(&v, image + at, 4); return v; }
static uint64_t at64(const uint8_t* image, unsigned at) { uint64_t v; std::memcpy(&v, image + at, 8); return v; }

// st0 = NaN, st1 = 0, st2 = -2.5, st3 = 2^63 - 1, and four empty ones; the word of flags has something in it.
static void fill(X86Context& c) {
    x87_fninit(c);
    x87_fldcw(c, 0x0C7F);
    x87_fild64(c, INT64_MAX);
    x87_push(c, -2.5);
    x87_push(c, 0);
    x87_push(c, kDefault);
    x87_fcom_st(c, 1);
}
static constexpr uint16_t kStatus = 4 << 11 | 0x4500 | 0x0001;
static constexpr uint16_t kTags = 2 << 8 | 1 << 10 | 0 << 12 | 0 << 14 | 0xFF;           // by physical number: 4 is st0

TEST_CASE(environment) {
    Unit u;
    X86Context& c = u.ctx;
    fill(c);
    CHECK_EQ(x87_fnstsw(c), kStatus);
    uint8_t image[108];
    std::memset(image, 0xEE, sizeof(image));
    x87_fnstenv(c, image, 28);
    CHECK_EQ(at32(image, 0), 0xFFFF0C7Fu);
    CHECK_EQ(at32(image, 4), 0xFFFF0000u | kStatus);
    CHECK_EQ(at32(image, 8), 0xFFFF0000u | kTags);
    CHECK_EQ(at32(image, 12), 0u);
    CHECK_EQ(at32(image, 16), 0u);
    CHECK_EQ(at32(image, 20), 0u);
    CHECK_EQ(at32(image, 24), 0xFFFF0000u);
    CHECK_EQ(image[28], 0xEE);
    x87_fldcw(c, 0x0040);
    x87_fnstenv(c, image, 14);                                                               // the 16-bit form, and exceptions that were not masked
    const uint8_t words[14] = {0x40, 0x00, uint8_t((kStatus | 0x8080) & 0xFF), uint8_t((kStatus | 0x8080) >> 8), uint8_t(kTags & 0xFF), uint8_t(kTags >> 8)};
    CHECK(!std::memcmp(image, words, 14));
    CHECK_EQ(c.fcw, 0x007F);                                                                 // now they are
    CHECK_EQ(x87_fnstsw(c), kStatus);
    x87_fninit(c);
    x87_fldenv(c, image, 14);
    CHECK_EQ(c.fcw, 0x0040);
    CHECK_EQ(x87_fnstsw(c), kStatus | 0x8080);
    CHECK_EQ(c.fempty, 0x0F);
    CHECK_BITS(x87_get(c, 2), -2.5);                                                         // the registers were there all the time
}

TEST_CASE(save) {
    Unit u;
    X86Context& c = u.ctx;
    for (const unsigned bytes : {94u, 108u}) {
        fill(c);
        uint8_t image[110];
        std::memset(image, 0xEE, sizeof(image));
        x87_fnsave(c, image, bytes);
        CHECK(image[bytes] == 0xEE && image[bytes + 1] == 0xEE);
        CHECK(c.fcw == 0x037F && c.fsw == 0 && c.ftop == 0 && c.fempty == 0xFF);             // as after fninit
        const uint8_t* r = image + bytes - 80;
        CHECK_EQ(at16(image, 0), 0x0C7F);
        CHECK_EQ(at16(image, bytes == 94 ? 2 : 4), kStatus);
        CHECK_EQ(at16(image, bytes == 94 ? 4 : 8), kTags);
        CHECK(at64(r, 0) == 0xC000000000000000ull && at16(r, 8) == 0xFFFF);
        CHECK(at64(r, 10) == 0 && at16(r, 18) == 0);
        CHECK(at64(r, 20) == 0xA000000000000000ull && at16(r, 28) == 0xC000);
        CHECK(at64(r, 30) == 0xFFFFFFFFFFFFFFFEull && at16(r, 38) == 0x403D);
        for (X87Reg& x : c.st) { x.d = 77; x.i = 77; }
        x87_frstor(c, image, bytes);
        CHECK_EQ(c.fcw, 0x0C7F);
        CHECK_EQ(x87_fnstsw(c), kStatus);
        CHECK_EQ(c.fempty, 0x0F);
        CHECK_BITS(x87_get(c, 0), kDefault);
        CHECK_BITS(x87_get(c, 1), 0.0);
        CHECK_BITS(x87_get(c, 2), -2.5);
        x87_pop(c); x87_pop(c); x87_pop(c);
        CHECK_EQ(x87_fist<int64_t>(c), INT64_MAX);                                          // with all its bits
    }
}

TEST_CASE(extended) {
    Unit u;
    X86Context& c = u.ctx;
    fill(c);
    for (unsigned n = 0; n < 8; ++n) for (unsigned k = 0; k < 4; ++k) c.xmm[n].u[k] = n << 8 | k;
    x86_ldmxcsr(c, 0x9FA1);
    uint8_t image[512];
    std::memset(image, 0xEE, sizeof(image));
    x87_fxsave(c, image);
    x86_ldmxcsr(c, 0x1F80);
    CHECK_EQ(at16(image, 0), 0x0C7F);
    CHECK_EQ(at16(image, 2), kStatus);
    CHECK_EQ(image[4], 0xF0);                                                                 // one bit for each full register, by its physical number
    for (unsigned n = 5; n < 0x18; ++n) CHECK_EQ(image[n], 0);
    CHECK_EQ(at32(image, 0x18), 0x9FA1u);
    CHECK_EQ(at32(image, 0x1C), 0xFFBFu);
    CHECK(at64(image, 0x20) == 0xC000000000000000ull && at64(image, 0x28) == 0xFFFF);
    CHECK(at64(image, 0x30) == 0 && at64(image, 0x38) == 0);
    CHECK(at64(image, 0x40) == 0xA000000000000000ull && at64(image, 0x48) == 0xC000);
    CHECK(at64(image, 0x50) == 0xFFFFFFFFFFFFFFFEull && at64(image, 0x58) == 0x403D);
    for (unsigned n = 0; n < 8; ++n) for (unsigned k = 0; k < 4; ++k) CHECK_EQ(at32(image, 0xA0 + 16 * n + 4 * k), n << 8 | k);
    for (unsigned n = 0x120; n < 512; ++n) CHECK_EQ(image[n], 0xEE);
    x87_fninit(c);
    std::memset(c.xmm, 0, sizeof(c.xmm));
    x87_fxrstor(c, image);
    const uint32_t mxcsr = c.mxcsr;
    x86_ldmxcsr(c, 0x1F80);
    CHECK_EQ(mxcsr, 0x9FA1u);
    CHECK_EQ(c.fcw, 0x0C7F);
    CHECK_EQ(x87_fnstsw(c), kStatus);
    CHECK_EQ(c.fempty, 0x0F);
    CHECK_BITS(x87_get(c, 2), -2.5);
    CHECK_EQ(c.xmm[7].u[3], 0x703u);
}

// The mm registers are the significands, with an exponent of ones, and survive both images.
TEST_CASE(media) {
    Unit u;
    X86Context& c = u.ctx;
    const auto start = [&] {
        x87_fninit(c);
        c.fempty = 0;
        c.fmmx = 1;
        for (unsigned n = 0; n < 8; ++n) c.st[n].mm = 0x0101010101010101ull * n;
    };
    uint8_t image[512];
    start();
    x87_fnsave(c, image, 108);
    CHECK_EQ(at16(image, 8), 0xAAAA);
    CHECK(at64(image, 28 + 30) == 0x0303030303030303ull && at16(image, 28 + 38) == 0xFFFF);
    CHECK_EQ(c.fmmx, 0);
    x87_frstor(c, image, 108);
    CHECK(c.fmmx == 1 && c.fempty == 0 && c.st[7].mm == 0x0707070707070707ull);
    start();
    x87_fxsave(c, image);
    x87_fninit(c);
    for (X87Reg& r : c.st) r.mm = 0;
    x87_fxrstor(c, image);
    CHECK(c.fmmx == 1 && c.st[1].mm == 0x0101010101010101ull && c.st[0].mm == 0);
    x87_push(c, 1);                                                                          // without emms every register is full
    CHECK_BITS(x87_get(c, 0), kDefault);
    x87_emms(c);
    x87_fnclex(c);
    x87_push(c, 1);
    CHECK_BITS(x87_get(c, 0), 1.0);
    CHECK_EQ(c.fsw & X87_IE, 0u);
}

TEST_MAIN_BEGIN
RUN(environment);
RUN(save);
RUN(extended);
RUN(media);
TEST_MAIN_END
