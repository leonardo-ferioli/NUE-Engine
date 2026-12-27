// AES: one round of FIPS 197 per instruction (nue_legacy/x64/x64_system.h). The host's own instructions where it has them, else tables that the compiler makes from the
// definition of the standard.
//
// A register is the state of the standard, column after column: byte r + 4 * c is row r of column c, so a 32-bit word is a column with row 0 in its lowest byte.
#include "nue_legacy/x64/x64_context.h"

#include <bit>

#if defined(__x86_64__)
#include <cpuid.h>
#include <wmmintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#if defined(__linux__)
#include <sys/auxv.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#endif

namespace {

// Both sets, AES and the carry-less product (clmul.cpp): there is no processor of interest with one of them.
bool processor_has_them() {
#if defined(__x86_64__)
    unsigned a = 0, b = 0, c = 0, d = 0;
    return __get_cpuid(1, &a, &b, &c, &d) != 0 && (c >> 25 & 1) != 0 && (c >> 1 & 1) != 0;
#elif defined(__aarch64__) && defined(__APPLE__)
    return true;
#elif defined(__aarch64__) && defined(__linux__)
    constexpr unsigned long kAes = 1ul << 3, kPmull = 1ul << 4;                  // HWCAP_AES, HWCAP_PMULL
    return (getauxval(AT_HWCAP) & (kAes | kPmull)) == (kAes | kPmull);
#elif defined(__aarch64__) && defined(_WIN32)
    return IsProcessorFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE) != 0;
#else
    return false;
#endif
}

// ---------------------------------------------------------------------------------------------------- the host's instructions
#if defined(__x86_64__)
#define NUE_AES_HOST 1
#define NUE_AES_ROUND(name, instruction) \
    __attribute__((target("aes"))) void name(V256& d, const V256& key) { \
        const __m128i state = _mm_loadu_si128(reinterpret_cast<const __m128i*>(d.b)); \
        _mm_storeu_si128(reinterpret_cast<__m128i*>(d.b), instruction(state, _mm_loadu_si128(reinterpret_cast<const __m128i*>(key.b)))); \
    }
NUE_AES_ROUND(host_enc, _mm_aesenc_si128)
NUE_AES_ROUND(host_enc_last, _mm_aesenclast_si128)
NUE_AES_ROUND(host_dec, _mm_aesdec_si128)
NUE_AES_ROUND(host_dec_last, _mm_aesdeclast_si128)
__attribute__((target("aes"))) void host_imc(V256& d, const V256& s) {
    _mm_storeu_si128(reinterpret_cast<__m128i*>(d.b), _mm_aesimc_si128(_mm_loadu_si128(reinterpret_cast<const __m128i*>(s.b))));
}
#elif defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
// ARM's first step adds the key before everything else, x86's adds it at the end: so the key here is 0, and the real one is added after. In assembly, because the compiler may
// have been told to build for a processor without them.
#define NUE_AES_HOST 1
#define NUE_AES_ROUND(name, instructions) \
    void name(V256& d, const V256& key) { \
        uint8x16_t state = vld1q_u8(d.b); \
        __asm__(".arch_extension aes\n\t" instructions : "+w"(state) : "w"(vdupq_n_u8(0))); \
        vst1q_u8(d.b, veorq_u8(state, vld1q_u8(key.b))); \
    }
NUE_AES_ROUND(host_enc, "aese %0.16b, %1.16b\n\taesmc %0.16b, %0.16b")
NUE_AES_ROUND(host_enc_last, "aese %0.16b, %1.16b")
NUE_AES_ROUND(host_dec, "aesd %0.16b, %1.16b\n\taesimc %0.16b, %0.16b")
NUE_AES_ROUND(host_dec_last, "aesd %0.16b, %1.16b")
void host_imc(V256& d, const V256& s) {
    uint8x16_t state = vld1q_u8(s.b);
    __asm__(".arch_extension aes\n\taesimc %0.16b, %0.16b" : "+w"(state));
    vst1q_u8(d.b, state);
}
#endif

// ---------------------------------------------------------------------------------------------------- tables
constexpr uint8_t twice(uint8_t v) { return uint8_t(v << 1 ^ (v >> 7) * 0x1B); }         // in the field of the standard, x^8 + x^4 + x^3 + x + 1
constexpr uint32_t column(uint8_t row0, uint8_t row1, uint8_t row2, uint8_t row3) {
    return uint32_t(row0) | uint32_t(row1) << 8 | uint32_t(row2) << 16 | uint32_t(row3) << 24;
}
constexpr uint8_t substitute(uint8_t reciprocal) {
    const uint8_t v = reciprocal;
    return uint8_t(v ^ std::rotl(v, 1) ^ std::rotl(v, 2) ^ std::rotl(v, 3) ^ std::rotl(v, 4) ^ 0x63);
}

struct Tables {
    uint8_t box[256] = {}, inverse_box[256] = {};
    uint32_t mix_box[256] = {};              // MixColumns after the substitution: what the byte in row 0 of a column adds to it. One in row n adds the same, turned by n bytes
    uint32_t unmix[256] = {};                // InvMixColumns, without a substitution
};
constexpr Tables make_tables() {
    Tables t;
    uint8_t power[255] = {}, v = 1;          // of 3, which gives every number but 0, so that the reciprocal of 3^i is 3^(255 - i)
    for (unsigned i = 0; i < 255; ++i) { power[i] = v; v = uint8_t(v ^ twice(v)); }
    t.box[0] = substitute(0);
    for (unsigned i = 0; i < 255; ++i) t.box[power[i]] = substitute(power[(255 - i) % 255]);
    for (unsigned i = 0; i < 256; ++i) {
        const uint8_t s = t.box[i], s2 = twice(s);
        t.inverse_box[s] = uint8_t(i);
        t.mix_box[i] = column(s2, s, s, uint8_t(s2 ^ s));
        const uint8_t x = uint8_t(i), x2 = twice(x), x4 = twice(x2), x8 = twice(x4);
        t.unmix[i] = column(uint8_t(x8 ^ x4 ^ x2), uint8_t(x8 ^ x), uint8_t(x8 ^ x4 ^ x), uint8_t(x8 ^ x2 ^ x));
    }
    return t;
}
constexpr Tables kTables = make_tables();
static_assert(kTables.box[0x53] == 0xED && kTables.inverse_box[0xED] == 0x53, "AES: the example of the standard, 5.1.1");

// ShiftRows takes row n of column c from column c + n: byte n + 4 * (c + n). The other way round it is column c - n, 13 being -3 modulo 16.
constexpr unsigned kForward = 5, kBackward = 13;
constexpr unsigned place(unsigned c, unsigned n, unsigned step) { return (4 * c + step * n) & 15; }

void enc(V256& d, const V256& key) {
    uint32_t r[4];
    for (unsigned c = 0; c < 4; ++c) {
        r[c] = key.u[c];
        for (unsigned n = 0; n < 4; ++n) r[c] ^= std::rotl(kTables.mix_box[d.b[place(c, n, kForward)]], int(8 * n));
    }
    std::memcpy(d.b, r, sizeof r);
}
void dec(V256& d, const V256& key) {
    uint32_t r[4];
    for (unsigned c = 0; c < 4; ++c) {
        r[c] = key.u[c];
        for (unsigned n = 0; n < 4; ++n) r[c] ^= std::rotl(kTables.unmix[kTables.inverse_box[d.b[place(c, n, kBackward)]]], int(8 * n));
    }
    std::memcpy(d.b, r, sizeof r);
}
void last(V256& d, const V256& key, const uint8_t* box, unsigned step) {
    uint8_t r[16];
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned n = 0; n < 4; ++n) r[4 * c + n] = uint8_t(box[d.b[place(c, n, step)]] ^ key.b[4 * c + n]);
    std::memcpy(d.b, r, sizeof r);
}
void imc(V256& d, const V256& s) {
    uint32_t r[4] = {};
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned n = 0; n < 4; ++n) r[c] ^= std::rotl(kTables.unmix[s.b[4 * c + n]], int(8 * n));
    std::memcpy(d.b, r, sizeof r);
}

}  // namespace

bool x64_host_crypto = processor_has_them();

#if defined(NUE_AES_HOST)
#define NUE_AES_EITHER(host, portable) do { if (x64_host_crypto) host; else portable; } while (0)
#else
#define NUE_AES_EITHER(host, portable) portable
#endif
void x64_aesenc(V256& d, const V256& key) { NUE_AES_EITHER(host_enc(d, key), enc(d, key)); }
void x64_aesenclast(V256& d, const V256& key) { NUE_AES_EITHER(host_enc_last(d, key), last(d, key, kTables.box, kForward)); }
void x64_aesdec(V256& d, const V256& key) { NUE_AES_EITHER(host_dec(d, key), dec(d, key)); }
void x64_aesdeclast(V256& d, const V256& key) { NUE_AES_EITHER(host_dec_last(d, key), last(d, key, kTables.inverse_box, kBackward)); }
void x64_aesimc(V256& d, const V256& s) { NUE_AES_EITHER(host_imc(d, s), imc(d, s)); }

// Words 1 and 3 with the substitution, each as it is and turned by a byte. Eight bytes from a table are no slower than the processor's instruction, whose constant would have
// to be known here.
void x64_aeskeygen(V256& d, const V256& s, uint32_t round_constant) {
    const auto substituted = [&](unsigned at) { return column(kTables.box[s.b[at]], kTables.box[s.b[at + 1]], kTables.box[s.b[at + 2]], kTables.box[s.b[at + 3]]); };
    const uint32_t one = substituted(4), three = substituted(12);
    d.u[0] = one;
    d.u[1] = std::rotr(one, 8) ^ round_constant;
    d.u[2] = three;
    d.u[3] = std::rotr(three, 8) ^ round_constant;
}
