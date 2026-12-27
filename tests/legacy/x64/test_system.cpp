// The helpers of the system family on every host (nue_legacy/x64/x64_system.h): AES against FIPS 197, the carry-less product, SSE4A and the string compares against known
// answers and, on x86-64, against the processor; rounding that changes in the middle of a function; the images of fxsave and xsave, byte by byte, there and back, and through
// the processor where it is an x86-64 one. The instructions one by one are in instructions/cases_system.cpp.
#include "nue_test.h"
#include "support/host.hpp"

#include <array>
#include <functional>
#include <utility>
#include <vector>

#if defined(__x86_64__)
#include <cpuid.h>
#include <nmmintrin.h>
#endif

namespace x64 = nue::legacy::x64;
using nue::x64test::Guest;
using nue::x64test::Trap;

struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state * 0x2545F4914F6CDD1Dull; }
    V256 vector() { V256 v; for (uint64_t& q : v.q) q = next(); return v; }
};
static bool same(const V256& a, const V256& b) { return std::memcmp(a.b, b.b, sizeof a.b) == 0; }
static uint64_t address_of(const void* p) { return reinterpret_cast<uint64_t>(p); }
static bool traps(const std::function<void()>& f, const char* text) {
    try { f(); } catch (const Trap& t) { return t.address == 0x1234 && t.why.find(text) != std::string::npos; }
    return false;
}

// Runs a test with the portable code, and once more with the processor's own instructions if it has them. The workflow shows the line that says which.
template <class F> static void with_both(const char* what, F f) {
    const bool has = x64_host_crypto;
    std::printf("%s: the portable code%s\n", what, has ? " and this processor's own instructions. Compared with known answers, both" : " alone: this host cannot run them itself");
    x64_host_crypto = false;
    f();
    x64_host_crypto = has;
    if (has) f();
}

// ---------------------------------------------------------------------------------------------------- AES
static V256 block(const char* hex) {
    V256 v{};
    for (int i = 0; i < 16; ++i) { unsigned byte = 0; std::sscanf(hex + 2 * i, "%2x", &byte); v.b[i] = uint8_t(byte); }
    return v;
}
// The round keys of a key of 4, 6 or 8 words, made as programs do it: aeskeygenassist gives word 3 of its source substituted, and the same turned and with the constant.
static std::vector<V256> expand(const std::vector<uint8_t>& key) {
    const size_t n = key.size() / 4, rounds = n + 7;
    std::vector<uint32_t> w(4 * rounds);
    std::memcpy(w.data(), key.data(), key.size());
    uint32_t constant = 1;
    for (size_t i = n; i < w.size(); ++i) {
        V256 last{}, helped{};
        last.u[3] = w[i - 1];
        x64_aeskeygen(helped, last, constant);
        uint32_t more = w[i - 1];
        if (i % n == 0) { more = helped.u[3]; constant = constant == 0x80 ? 0x1B : constant << 1; }
        else if (n == 8 && i % n == 4) more = helped.u[2];
        w[i] = w[i - n] ^ more;
    }
    std::vector<V256> keys(rounds);
    for (size_t i = 0; i < rounds; ++i) std::memcpy(keys[i].b, &w[4 * i], 16);
    return keys;
}
static void add_key(V256& d, const V256& key) { d.q[0] ^= key.q[0]; d.q[1] ^= key.q[1]; }

static void aes_vectors() {
    const std::vector<V256> example = expand({0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6, 0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c});
    CHECK(same(example.back(), block("d014f9a8c9ee2589e13f0cc8b6630ca6")));  // appendix A.1
    const V256 plain = block("00112233445566778899aabbccddeeff");            // appendix C
    static constexpr struct { size_t bytes; const char* cipher; } kKeys[] = {
        {16, "69c4e0d86a7b0430d8cdb78070b4c55a"}, {24, "dda97ca4864cdfe06eaf70a0ec0d7191"}, {32, "8ea2b7ca516745bfeafc49904b496089"}};
    for (const auto& k : kKeys) {
        std::vector<uint8_t> key(k.bytes);
        for (size_t i = 0; i < key.size(); ++i) key[i] = uint8_t(i);
        const std::vector<V256> keys = expand(key);
        V256 v = plain;
        add_key(v, keys[0]);
        for (size_t i = 1; i + 1 < keys.size(); ++i) x64_aesenc(v, keys[i]);
        x64_aesenclast(v, keys.back());
        CHECK(same(v, block(k.cipher)));
        add_key(v, keys.back());                       // back, by the cipher that wants its keys mixed
        for (size_t i = keys.size() - 2; i > 0; --i) { V256 mixed{}; x64_aesimc(mixed, keys[i]); x64_aesdec(v, mixed); }
        x64_aesdeclast(v, keys[0]);
        CHECK(same(v, plain));
    }
    V256 v = block("00102030405060708090a0b0c0d0e0f0");                      // C.1, the first round
    x64_aesenc(v, block("d6aa74fdd2af72fadaa678f1d6ab76fe"));
    CHECK(same(v, block("89d810e8855ace682d1843d8cb128fe4")));

    Random random;                                     // the upper half stays; a register can be its own key
    for (void (*const f)(V256&, const V256&) : {&x64_aesenc, &x64_aesenclast, &x64_aesdec, &x64_aesdeclast, &x64_aesimc}) {
        const V256 a = random.vector();
        V256 b = a, c = a;
        f(b, a);
        f(c, c);
        CHECK(same(b, c) && b.q[2] == a.q[2] && b.q[3] == a.q[3] && b.q[0] != a.q[0]);
    }
}
TEST_CASE(aes) {
    with_both("AES", &aes_vectors);
    if (!x64_host_crypto) return;
    Random random;
    for (int i = 0; i < 2000; ++i) {
        const V256 a = random.vector(), key = random.vector();
        for (void (*const f)(V256&, const V256&) : {&x64_aesenc, &x64_aesenclast, &x64_aesdec, &x64_aesdeclast, &x64_aesimc}) {
            V256 host = a, portable = a;
            f(host, key);
            x64_host_crypto = false;
            f(portable, key);
            x64_host_crypto = true;
            CHECK(same(host, portable));
        }
    }
}

// ---------------------------------------------------------------------------------------------------- carry-less product
static void product_vectors() {
    // Intel's paper on the instruction (323640), its worked example.
    V256 a{}, b{};
    a.q[1] = 0x7b5b546573745665; a.q[0] = 0x63746f725d53475d;
    b.q[1] = 0x4869285368617929; b.q[0] = 0x5b477565726f6e5d;
    const auto is = [&](V256 r, uint64_t high, uint64_t low) { return r.q[1] == high && r.q[0] == low && r.q[2] == 0 && r.q[3] == 0; };
    V256 r = a; x64_pclmulqdq<0x00>(r, b); CHECK(is(r, 0x1d4d84c85c3440c0, 0x929633d5d36f0451));
    r = a; x64_pclmulqdq<0x01>(r, b); CHECK(is(r, 0x1a2bf6db3a30862f, 0xbabf262df4b7d5c9));
    r = a; x64_pclmulqdq<0x10>(r, b); CHECK(is(r, 0x1bd17c8d556ab5a1, 0x7fa540ac2a281315));
    r = a; x64_pclmulqdq<0x11>(r, b); CHECK(is(r, 0x1d1e1f2c592e7c45, 0xd66ee03e410fd4ed));
    x64_clmul(r, ~0ull, ~0ull);
    CHECK(is(r, 0x5555555555555555, 0x5555555555555555));                    // a square spreads the bits
    Random random;
    for (int i = 0; i < 2000; ++i) {
        const uint64_t x = random.next(), y = random.next() >> (i & 63);
        uint64_t low = 0, high = 0;
        for (int n = 0; n < 64; ++n) if (y >> n & 1) { low ^= x << n; high ^= n ? x >> (64 - n) : 0; }
        x64_clmul(r, x, y);
        CHECK(is(r, high, low));
    }
}
TEST_CASE(carryless_product) { with_both("carry-less product", &product_vectors); }

// ---------------------------------------------------------------------------------------------------- SSE4A
TEST_CASE(fields) {
    V256 v{};
    v.q[0] = 0x1122334455667788; v.q[1] = 5; v.q[2] = 6; v.q[3] = 7;
    V256 r = v;
    x64_extrq(r, 8, 16);
    CHECK(r.q[0] == 0x66 && r.q[1] == 0 && r.q[2] == 6 && r.q[3] == 7);
    r = v; x64_extrq(r, 0, 0); CHECK(r.q[0] == v.q[0]);                      // 0 is 64
    r = v; x64_extrq(r, 0, 60); CHECK(r.q[0] == 1);
    r = v; x64_insertq(r, 0xABCDEF, 12, 4); CHECK(r.q[0] == 0x112233445566DEF8 && r.q[1] == 0 && r.q[2] == 6 && r.q[3] == 7);
    r = v; x64_insertq(r, 0xABCDEF, 0, 0); CHECK(r.q[0] == 0xABCDEF);
    r = v; x64_insertq(r, 0xABCDEF, 32, 48); CHECK(r.q[0] == 0xCDEF334455667788);      // cut off at the top
    Random random;
    for (uint32_t length = 0; length < 64; ++length)
        for (uint32_t index = 0; index < 64; ++index) {                      // bit by bit; the bits above the six that count are noise
            const uint64_t a = random.next(), b = random.next(), noise = random.next() & 0xC0;
            uint64_t out = 0, in = a;
            for (uint32_t i = 0; i < (length ? length : 64) && index + i < 64; ++i) {
                out |= (a >> (index + i) & 1) << i;
                in = (in & ~(1ull << (index + i))) | (b >> i & 1) << (index + i);
            }
            r.q[0] = a; x64_extrq(r, length | uint32_t(noise), index | uint32_t(noise)); CHECK(r.q[0] == out);
            r.q[0] = a; x64_insertq(r, b, length | uint32_t(noise), index | uint32_t(noise)); CHECK(r.q[0] == in);
        }
}

// ---------------------------------------------------------------------------------------------------- string compares
struct StringAnswer { uint64_t index, flags, mask[2]; bool operator==(const StringAnswer&) const = default; };
struct StringAnswers { StringAnswer implicit, with_lengths; bool operator==(const StringAnswers&) const = default; };
using StringFunction = StringAnswers (*)(const V256&, const V256&, int64_t, int64_t);
static constexpr uint64_t kStatus = X64_F_CF | X64_F_PF | X64_F_AF | X64_F_ZF | X64_F_SF | X64_F_OF;

template <uint8_t imm> static StringAnswers translated(const V256& a, const V256& b, int64_t a_length, int64_t b_length) {
    StringAnswers r{};
    X64Context c{};
    const auto start = [&](uint64_t upper) {           // every flag set: each has to be written. The other half of the lengths is noise for a form that reads 32 bits
        c.cf = c.zf = c.sf = c.of = c.pf = c.af = 1;
        c.r[X64_RAX] = upper ? uint32_t(a_length) | upper : uint64_t(a_length);
        c.r[X64_RDX] = upper ? uint32_t(b_length) | upper : uint64_t(b_length);
        c.r[X64_RCX] = ~0ull;
        for (uint64_t& q : c.v[0].q) q = ~0ull;
    };
    constexpr uint64_t kNoise = 0x7000000300000000;
    const auto status = [&] { return x64_flags_word(c) & kStatus; };
    const auto index = [&](StringAnswer& k) { k.index = c.r[X64_RCX]; k.flags = status(); };
    const auto mask = [&](StringAnswer& k) { k.mask[0] = c.v[0].q[0]; k.mask[1] = c.v[0].q[1]; };
    constexpr uint32_t kAll = uint32_t(kStatus);
    start(kNoise); x64_pcmpistri<imm>(c, a, b, kAll); index(r.implicit);
    start(kNoise); x64_pcmpistrm<imm, false>(c, a, b, kAll); mask(r.implicit);
    CHECK(c.v[0].q[2] == ~0ull && c.r[X64_RCX] == ~0ull && status() == r.implicit.flags);
    start(kNoise); x64_pcmpestri<imm, uint32_t>(c, a, b, kAll); index(r.with_lengths);
    start(0); x64_pcmpestri<imm, uint64_t>(c, a, b, kAll);
    CHECK(c.r[X64_RCX] == r.with_lengths.index && status() == r.with_lengths.flags);
    start(kNoise); x64_pcmpestrm<imm, uint32_t, true>(c, a, b, kAll); mask(r.with_lengths);
    CHECK(c.v[0].q[2] == 0 && c.v[0].q[3] == 0 && status() == r.with_lengths.flags);
    start(kNoise); x64_pcmpistri<imm>(c, a, b, X64_F_ZF);                    // only the flag that somebody reads
    CHECK((status() | X64_F_ZF) == kStatus && c.zf == (r.implicit.flags >> 6 & 1));
    return r;
}
#if defined(__x86_64__)
template <uint8_t imm> __attribute__((target("sse4.2"))) static StringAnswers processor(const V256& x, const V256& y, int64_t a_length, int64_t b_length) {
    const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(x.b)), b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(y.b));
    const int m = int(a_length), n = int(b_length);
    const auto word = [](int cf, int zf, int sf, int of) { return uint64_t(cf | zf << 6 | sf << 7 | of << 11); };
    StringAnswers r{};
    r.implicit.index = uint64_t(_mm_cmpistri(a, b, imm));
    r.implicit.flags = word(_mm_cmpistrc(a, b, imm), _mm_cmpistrz(a, b, imm), _mm_cmpistrs(a, b, imm), _mm_cmpistro(a, b, imm));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(r.implicit.mask), _mm_cmpistrm(a, b, imm));
    r.with_lengths.index = uint64_t(_mm_cmpestri(a, m, b, n, imm));
    r.with_lengths.flags = word(_mm_cmpestrc(a, m, b, n, imm), _mm_cmpestrz(a, m, b, n, imm), _mm_cmpestrs(a, m, b, n, imm), _mm_cmpestro(a, m, b, n, imm));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(r.with_lengths.mask), _mm_cmpestrm(a, m, b, n, imm));
    return r;
}
template <size_t... i> static constexpr std::array<StringFunction, sizeof...(i)> all_of_the_processor(std::index_sequence<i...>) { return {&processor<uint8_t(i)>...}; }
static bool processor_has(unsigned bit) { unsigned a = 0, b = 0, c = 0, d = 0; return __get_cpuid(1, &a, &b, &c, &d) != 0 && (c >> bit & 1) != 0; }
#endif
template <size_t... i> static constexpr std::array<StringFunction, sizeof...(i)> all_translated(std::index_sequence<i...>) { return {&translated<uint8_t(i)>...}; }

// Few different characters, so that some are found, and zeros at any place, so that the strings end.
static V256 text(Random& random) {
    const uint64_t kind = random.next() >> 62;
    V256 v{};
    for (int i = 0; i < 16; ++i) {
        const uint64_t r = random.next();
        v.b[i] = uint8_t(kind == 0 ? r >> 56 : kind == 1 ? 'a' + (r >> 62) : kind == 2 ? 0x7E + (r >> 62) : (r >> 32) % 3);
    }
    const uint64_t r = random.next();
    if (r >> 62 == 0) v.b[r & 15] = 0;
    return v;
}
TEST_CASE(strings) {
    static constexpr auto kTranslated = all_translated(std::make_index_sequence<256>{});
#if defined(__x86_64__)
    static constexpr auto kProcessor = all_of_the_processor(std::make_index_sequence<256>{});
    const bool ask = processor_has(20);                // SSE4.2
    if (ask) std::printf("string compares, the portable code. Compared with this processor\n");
#endif
    Random random;
    uint64_t hash = 0xCBF29CE484222325ull;
    int wrong = 0;
    for (int round = 0; round < 48; ++round) {
        const V256 a = text(random), b = text(random);
        const int64_t m = int64_t(random.next() >> 32) % 41 - 20, n = int64_t(random.next() >> 32) % 41 - 20;        // too long and negative ones among them
        for (unsigned imm = 0; imm < 256; ++imm) {
            const StringAnswers r = kTranslated[imm](a, b, m, n);
            for (const StringAnswer* k : {&r.implicit, &r.with_lengths})
                for (const uint64_t word : {k->index, k->flags, k->mask[0], k->mask[1]}) hash = (hash ^ word) * 0x100000001B3ull;
#if defined(__x86_64__)
            if (ask && !(r == kProcessor[imm](a, b, m, n)) && ++wrong < 10) std::printf("  immediate %02x, round %d: not what the processor says\n", imm, round);
#endif
        }
    }
    CHECK_EQ(wrong, 0);
    // The same answers on every host: those of a model that was compared with a processor, all of this at once.
    CHECK_EQ(hash, 0x7a81e8d3718587cdull);
}

// ---------------------------------------------------------------------------------------------------- MXCSR
static uint64_t guest_image = 0x1230;                  // so that the first ldmxcsr of the guest is at 1234
#define NUE_GUEST_CODE(...) __VA_ARGS__
static X64_FUNC(divide_three_times) {
#include "instructions/system_guest.inc"
    c.r[X64_RSP] += 8;
}
// The same with the change in sight of the compiler, as it is after optimisation at link time: only the barriers keep the divisions in their places then.
X64_INLINE void set_rounding(uint64_t mode) {          // as in MXCSR: 0 nearest, 1 down, 2 up
#if defined(__x86_64__)
    _mm_setcsr(uint32_t(0x1F80 | mode << 13));
#elif defined(__aarch64__)
    __asm__ volatile("msr fpcr, %0" : : "r"((mode == 1 ? 2ull : mode == 2 ? 1ull : 0ull) << 22));
#endif
}
static X64_FUNC(divide_in_sight) {
    x64_divss(c.v[0], c.v[3]);
    x64_mode_barrier(c); set_rounding(1); x64_mode_barrier(c);
    x64_divss(c.v[1], c.v[3]);
    x64_mode_barrier(c); set_rounding(2); x64_mode_barrier(c);
    x64_divss(c.v[2], c.v[3]);
}
TEST_CASE(barriers) {
    const x64::HostFloatMode keep;
    x64::apply_mxcsr(0x1F80);
    X64Context c{};
    for (int i = 0; i < 3; ++i) c.v[i].f[0] = 1.0f;
    c.v[3].f[0] = 3.0f;
    x64_mode_barrier(c);
    divide_in_sight(c);
    x64_mode_barrier(c);
    CHECK(c.v[0].u[0] == 0x3EAAAAAB && c.v[1].u[0] == 0x3EAAAAAA && c.v[2].u[0] == 0x3EAAAAAB);
}
TEST_CASE(rounding) {
    const x64::HostFloatMode keep;
    Guest g(x64::Abi::Win64);
    x64::apply_mxcsr(g.c.mxcsr);
    const auto divide = [&](uint32_t first, uint32_t second, uint32_t* stored) {
        for (int i = 0; i < 3; ++i) g.c.v[i].f[0] = 1.0f;
        g.c.v[3].f[0] = 3.0f;
        const uint32_t modes[2] = {first, second};
        g.c.r[X64_RDI] = address_of(modes);
        g.c.r[X64_RSI] = address_of(stored);
        x64_push64(g.c, 0);
        x64_mode_barrier(g.c);                         // or the compiler divides 1 by 3 itself
        divide_three_times(g.c);
    };
    uint32_t stored = 0;
    divide(0x3F80, 0x5F81, &stored);                   // down, up; the sticky flags come back as they were loaded
    CHECK_EQ(g.c.v[0].u[0], 0x3EAAAAABu);
    CHECK_EQ(g.c.v[1].u[0], 0x3EAAAAAAu);
    CHECK_EQ(g.c.v[2].u[0], 0x3EAAAAABu);
    CHECK_EQ(stored, 0x3F80u);
    CHECK_EQ(g.c.mxcsr, 0x5F81u);
    divide(0x7F80, 0x1F80, &stored);                   // toward zero, nearest
    CHECK_EQ(g.c.v[0].u[0], 0x3EAAAAABu);              // still up
    CHECK_EQ(g.c.v[1].u[0], 0x3EAAAAAAu);
    CHECK_EQ(g.c.v[2].u[0], 0x3EAAAAABu);

    // Subnormal results: kept, and flushed as PlayStation 4 starts its threads.
    V256 a{}, b{};
    b.f[0] = 0.25f;
    for (const uint32_t mode : {0x1F80u, 0x9FC0u}) {
        a.u[0] = 0x00800000;                           // the smallest normal number
        g.c.v[4] = a; g.c.v[5] = b;
        x64_mode_barrier(g.c); x64_ldmxcsr(g.c, mode, 0); x64_mode_barrier(g.c);
        x64_mulss(g.c.v[4], g.c.v[5]);
        x64_mode_barrier(g.c);
        CHECK_EQ(g.c.v[4].u[0], mode == 0x1F80 ? 0x00200000u : 0u);
    }
    CHECK(!traps([&] { x64_ldmxcsr(g.c, 0x21F80, 0x1234); }, ""));           // bit 17: AMD's processors have it
    CHECK_EQ(g.c.mxcsr, 0x21F80u);
    CHECK(traps([&] { x64_ldmxcsr(g.c, 0x11F80, 0x1234); }, "MXCSR"));
    CHECK(traps([&] { divide(0x80001F80, 0x1F80, &stored); }, "MXCSR"));
    CHECK_EQ(g.c.mxcsr, 0x21F80u);
}

// ---------------------------------------------------------------------------------------------------- saved state
static constexpr size_t kImage = 832;
struct alignas(64) Image {
    uint8_t b[kImage + 64];
    explicit Image(uint64_t parts = 0) { std::memset(b, 0xEE, sizeof b); std::memset(b + 512, 0, 64); std::memcpy(b + 512, &parts, 8); }
    template <class T> T at(size_t place) const { T v; std::memcpy(&v, b + place, sizeof v); return v; }
    template <class T> void put(size_t place, T v) { std::memcpy(b + place, &v, sizeof v); }
    bool untouched(size_t from, size_t to) const { for (size_t i = from; i < to; ++i) if (b[i] != 0xEE) return false; return true; }
    bool zeros(size_t from, size_t to) const { for (size_t i = from; i < to; ++i) if (b[i] != 0) return false; return true; }
};
// Something in every register: three numbers on the stack, flags in the status word, one more value in a register that is free.
static X64Context busy() {
    X64Context c{};
    Random random;
    for (V256& v : c.v) v = random.vector();
    c.mxcsr = 0x9FC0;
    x64_fninit(c);
    x64_fldcw(c, 0x027F);
    x64_fld(c, x64_f80_from_double(-2.5));
    x64_fld_constant(c, 0x4000, 0xC90FDAA22168C234ull, true);
    x64_fld(c, x64_f80_from_int(-7));
    x64_fld(c, x64_f80_from_int(11));
    x64_st_pop(c);
    c.fsw = X64_X87_PE | X64_X87_C3 | X64_X87_C0;
    return c;
}
static bool same_x87(const X64Context& a, const X64Context& b) {
    return a.fcw == b.fcw && a.fsw == b.fsw && a.ftop == b.ftop && a.ftag == b.ftag && std::memcmp(a.st, b.st, sizeof a.st) == 0;
}
static bool same_vectors(const X64Context& a, const X64Context& b, size_t from, size_t to) {
    for (int i = 0; i < 16; ++i) if (std::memcmp(a.v[i].b + from, b.v[i].b + from, to - from) != 0) return false;
    return true;
}
static X64Context other() { X64Context c{}; Random random; random.state = 77; for (V256& v : c.v) v = random.vector(); c.mxcsr = 0x1F80; x64_fninit(c); return c; }

TEST_CASE(fxsave) {
    const x64::HostFloatMode keep;
    const X64Context c = busy();
    Image image;
    x64_fxsave(c, address_of(image.b));
    CHECK_EQ(image.at<uint16_t>(0), 0x027F);
    CHECK_EQ(image.at<uint16_t>(2), 0x4120 | 5 << 11);     // C3, C0, inexact; three of eight registers in use, so the top is 5
    CHECK_EQ(image.at<uint8_t>(4), 0xE0);              // registers 5, 6 and 7, one bit each
    CHECK(image.zeros(5, 24));
    CHECK_EQ(image.at<uint32_t>(24), 0x9FC0);
    CHECK_EQ(image.at<uint32_t>(28), 0x2FFFF);
    CHECK(image.at<uint64_t>(32) == 0xE000000000000000ull && image.at<uint16_t>(40) == 0xC001 && image.zeros(42, 48));       // st(0) = -7
    CHECK(image.at<uint64_t>(48) == 0xC90FDAA22168C235ull && image.at<uint16_t>(56) == 0x4000);                             // st(1) = pi
    CHECK(image.at<uint64_t>(32 + 7 * 16) == 0xB000000000000000ull && image.at<uint16_t>(40 + 7 * 16) == 0x4002);             // st(7), which is free, still has the 11
    for (int i = 0; i < 16; ++i) CHECK(std::memcmp(image.b + 160 + 16 * i, c.v[i].b, 16) == 0);
    CHECK(image.untouched(416, 512) && image.untouched(576, sizeof image.b));

    X64Context back = other();
    const X64Context before = back;
    x64_fxrstor(back, address_of(image.b), 0x1234);
    CHECK(same_x87(back, c) && same_vectors(back, c, 0, 16) && same_vectors(back, before, 16, 32));     // the upper halves are not in it
    CHECK_EQ(back.mxcsr, 0x9FC0u);
    image.put<uint32_t>(24, 0x01001F80);
    X64Context refused = before;
    CHECK(traps([&] { x64_fxrstor(refused, address_of(image.b), 0x1234); }, "MXCSR"));
    CHECK(std::memcmp(&refused, &before, sizeof before) == 0);
}

TEST_CASE(xsave) {
    const x64::HostFloatMode keep;
    X64Context c = busy();
    const auto save = [&](uint64_t parts, Image& image, bool opt = false) {
        c.r[X64_RAX] = parts | 0xFFFFFFF800000000;     // the upper half does not count
        c.r[X64_RDX] = 0x40000000;                     // a part that this processor does not have
        (opt ? x64_xsaveopt : x64_xsave)(c, address_of(image.b));
    };
    Image all, fx;
    save(~0u, all);                                    // parts that do not exist are not asked for
    x64_fxsave(c, address_of(fx.b));
    CHECK(std::memcmp(all.b, fx.b, 512) == 0);         // the first 512 bytes are an image of fxsave
    CHECK_EQ(all.at<uint64_t>(512), 7);
    CHECK(all.zeros(520, 576) && all.untouched(kImage, sizeof all.b));
    for (int i = 0; i < 16; ++i) CHECK(std::memcmp(all.b + 576 + 16 * i, c.v[i].b + 16, 16) == 0);

    // One part: the others' memory and the others' bits stay as they were. MXCSR goes with either part of the vectors.
    Image x87(4), sse(1), avx(8);
    save(1, x87);
    CHECK(x87.at<uint64_t>(512) == 5 && x87.untouched(24, 32) && x87.untouched(160, 512) && x87.untouched(576, sizeof x87.b));
    CHECK(std::memcmp(x87.b, fx.b, 24) == 0 && std::memcmp(x87.b + 32, fx.b + 32, 128) == 0);
    save(2, sse);
    CHECK(sse.at<uint64_t>(512) == 3 && sse.untouched(0, 24) && sse.untouched(32, 160) && sse.untouched(576, sizeof sse.b));
    CHECK(std::memcmp(sse.b + 24, fx.b + 24, 8) == 0 && std::memcmp(sse.b + 160, fx.b + 160, 256) == 0);
    save(4, avx);
    CHECK(avx.at<uint64_t>(512) == 12 && avx.untouched(0, 24) && avx.untouched(32, 512) && avx.at<uint32_t>(24) == 0x9FC0);

    X64Context back = other();
    back.r[X64_RAX] = 7;
    x64_xrstor(back, address_of(all.b), 0x1234);
    CHECK(same_x87(back, c) && same_vectors(back, c, 0, 32) && back.mxcsr == 0x9FC0);
    // Only what is asked for changes; what is asked for and is not in the image starts again.
    const X64Context before = other();
    back = before; back.r[X64_RAX] = 1;
    x64_xrstor(back, address_of(all.b), 0x1234);
    CHECK(same_x87(back, c) && same_vectors(back, before, 0, 32) && back.mxcsr == 0x1F80);
    all.put<uint64_t>(512, 4);
    back = c; back.mxcsr = 0x1F80; back.r[X64_RAX] = 7; back.r[X64_RDX] = 0;
    x64_xrstor(back, address_of(all.b), 0x1234);
    X64Context empty{};
    x64_fninit(empty);
    CHECK(same_x87(back, empty) && same_vectors(back, empty, 0, 16) && same_vectors(back, c, 16, 32) && back.mxcsr == 0x9FC0);

    // The unit after fninit with nothing in its registers: xsave writes it and says that it is not there, xsaveopt does not write it.
    c = empty;
    c.mxcsr = 0x1F80;
    Image plain(1), opt(1);
    save(7, plain);
    save(7, opt, true);
    CHECK(plain.at<uint64_t>(512) == 6 && plain.at<uint16_t>(0) == 0x037F && plain.zeros(32, 160));
    CHECK(opt.at<uint64_t>(512) == 6 && opt.untouched(0, 24) && opt.untouched(32, 160) && opt.zeros(160, 416));
    c.st[2].b[3] = 1;                                  // a number that is left in a free register is something
    save(7, opt, true);
    CHECK(opt.at<uint64_t>(512) == 7 && opt.at<uint16_t>(0) == 0x037F);

    static constexpr struct { size_t place; uint64_t value; const char* text; } kRefused[] = {
        {512, 8, "header"}, {520, 1ull << 63, "header"}, {528, 1, "header"}, {24, 0x10000, "MXCSR"}};
    for (const auto& k : kRefused) {
        Image wrong(7);
        wrong.put<uint32_t>(24, 0x1F80);
        wrong.put<uint64_t>(k.place, k.value);
        back = before; back.r[X64_RAX] = 7;
        CHECK(traps([&] { x64_xrstor(back, address_of(wrong.b), 0x1234); }, k.text));
        CHECK(same_vectors(back, before, 0, 32) && same_x87(back, before));
    }
}

#if defined(__x86_64__)
// The processor loads our images and says what it has then. In one piece of assembly, with this program's own state saved first and back at the end, so the compiler sees nothing.
TEST_CASE(through_the_processor) {
    const x64::HostFloatMode keep;
    const X64Context c = busy();
    Image ours, theirs, host;
    x64_fxsave(c, address_of(ours.b));
    __asm__ volatile("fxsave64 (%0)\n\tfxrstor64 (%1)\n\tfxsave64 (%2)\n\tfxrstor64 (%0)" : : "r"(host.b), "r"(ours.b), "r"(theirs.b) : "memory");
    const auto same_fx = [](const Image& a, const Image& b) {                // without the pointers, the valid bits of MXCSR, and the bytes between the registers of the stack
        bool same = std::memcmp(a.b, b.b, 6) == 0 && std::memcmp(a.b + 24, b.b + 24, 4) == 0 && std::memcmp(a.b + 160, b.b + 160, 256) == 0;
        for (int i = 0; i < 8; ++i) same = same && std::memcmp(a.b + 32 + 16 * i, b.b + 32 + 16 * i, 10) == 0;
        return same;
    };
    CHECK(same_fx(ours, theirs));
    X64Context back = other();
    x64_fxrstor(back, address_of(theirs.b), 0x1234);   // and one that the processor wrote
    CHECK(same_x87(back, c) && same_vectors(back, c, 0, 16));

    if (!processor_has(27) || !processor_has(28)) { std::printf("  no xsave with AVX here\n"); return; }
    for (const uint64_t parts : {7u, 6u, 5u, 3u, 4u, 0u}) {                  // what is not in the image starts again
        Image image(0), has, fx, start(0);
        X64Context asked = c;
        asked.r[X64_RAX] = 7;
        x64_xsave(asked, address_of(image.b));
        image.put<uint64_t>(512, parts);
        Image again(0);
        __asm__ volatile("xsave64 (%0)\n\txrstor64 (%1)\n\tfxsave64 (%2)\n\txsave64 (%3)\n\txrstor64 (%0)"
                         : : "r"(start.b), "r"(image.b), "r"(fx.b), "r"(again.b), "a"(7), "d"(0) : "memory");
        X64Context mine = other(), its = other();
        mine.r[X64_RAX] = its.r[X64_RAX] = 7;
        x64_xrstor(mine, address_of(image.b), 0x1234);
        x64_fxsave(mine, address_of(has.b));
        CHECK(same_fx(has, fx));
        x64_xrstor(its, address_of(again.b), 0x1234);
        CHECK(same_x87(mine, its) && same_vectors(mine, its, 0, 32) && mine.mxcsr == its.mxcsr);
    }
}
#endif

TEST_MAIN_BEGIN
    RUN(aes);
    RUN(carryless_product);
    RUN(fields);
    RUN(strings);
    RUN(barriers);
    RUN(rounding);
    RUN(fxsave);
    RUN(xsave);
#if defined(__x86_64__)
    RUN(through_the_processor);
#endif
TEST_MAIN_END
