// The helpers of mmx.h against loops over lanes in 64-bit integers: exact results, which are then cut or clamped to the lane.
#include "values.hpp"

#include "nue_legacy/x86/function_table.hpp"

#include <array>
#include <utility>

using namespace simd_test;

namespace {

template <class T> int64_t lane(uint64_t v, unsigned n) { return int64_t(T(v >> sizeof(T) * 8 * n)); }
template <class T> uint64_t cut(int64_t v, unsigned n) { return uint64_t(std::make_unsigned_t<T>(v)) << sizeof(T) * 8 * n; }
template <class T> int64_t clamp(int64_t v) { return v < int64_t(std::numeric_limits<T>::min()) ? std::numeric_limits<T>::min() : v > int64_t(std::numeric_limits<T>::max()) ? std::numeric_limits<T>::max() : v; }
template <class T, class F> uint64_t each(uint64_t d, uint64_t s, F f) {
    uint64_t r = 0;
    for (unsigned n = 0; n < 8 / sizeof(T); ++n) r |= cut<T>(f(lane<T>(d, n), lane<T>(s, n)), n);
    return r;
}
// One place at a time; after 64 of them nothing changes any more.
template <class T, class F> uint64_t shift(uint64_t d, uint64_t count, F one_place) {
    return each<T>(d, 0, [&](int64_t v, int64_t) { for (uint64_t n = 0; n < count && n < 64; ++n) v = one_place(v); return v; });
}
template <class T> uint64_t left(uint64_t d, uint64_t s) { return shift<T>(d, s, [](int64_t v) { return int64_t(uint64_t(v) * 2); }); }
template <class T> uint64_t right(uint64_t d, uint64_t s) { return shift<T>(d, s, [](int64_t v) { return v / 2; }); }                   // T is unsigned
template <class T> uint64_t right_signed(uint64_t d, uint64_t s) { return shift<T>(d, s, [](int64_t v) { return (v - (v & 1)) / 2; }); }
uint64_t left64(uint64_t d, uint64_t s) { for (uint64_t n = 0; n < s && n < 64; ++n) d += d; return d; }
uint64_t right64(uint64_t d, uint64_t s) { for (uint64_t n = 0; n < s && n < 64; ++n) d /= 2; return d; }

template <class From, class To> uint64_t pack(uint64_t d, uint64_t s) {
    const unsigned half = 8 / sizeof(From);
    uint64_t r = 0;
    for (unsigned n = 0; n < half; ++n) r |= cut<To>(clamp<To>(lane<From>(d, n)), n) | cut<To>(clamp<To>(lane<From>(s, n)), n + half);
    return r;
}
template <class T, bool High> uint64_t unpack(uint64_t d, uint64_t s) {
    const unsigned half = 4 / sizeof(T);
    uint64_t r = 0;
    for (unsigned n = 0; n < half; ++n) r |= cut<T>(lane<T>(d, n + (High ? half : 0)), 2 * n) | cut<T>(lane<T>(s, n + (High ? half : 0)), 2 * n + 1);
    return r;
}

using Two = uint64_t (*)(uint64_t d, uint64_t s);
struct Case { const char* name; Two helper, expected; };
#define HELPER(name) #name, [](uint64_t d, uint64_t s) { return mmx_##name(d, s); }
#define EACH(T, expression) [](uint64_t d, uint64_t s) { return each<T>(d, s, [](int64_t a, int64_t b) -> int64_t { return expression; }); }

const Case kCases[] = {
    {HELPER(paddb), EACH(uint8_t, a + b)}, {HELPER(paddw), EACH(uint16_t, a + b)}, {HELPER(paddd), EACH(uint32_t, a + b)},
    {HELPER(psubb), EACH(uint8_t, a - b)}, {HELPER(psubw), EACH(uint16_t, a - b)}, {HELPER(psubd), EACH(uint32_t, a - b)},
    {HELPER(paddsb), EACH(int8_t, clamp<int8_t>(a + b))}, {HELPER(paddsw), EACH(int16_t, clamp<int16_t>(a + b))},
    {HELPER(paddusb), EACH(uint8_t, clamp<uint8_t>(a + b))}, {HELPER(paddusw), EACH(uint16_t, clamp<uint16_t>(a + b))},
    {HELPER(psubsb), EACH(int8_t, clamp<int8_t>(a - b))}, {HELPER(psubsw), EACH(int16_t, clamp<int16_t>(a - b))},
    {HELPER(psubusb), EACH(uint8_t, clamp<uint8_t>(a - b))}, {HELPER(psubusw), EACH(uint16_t, clamp<uint16_t>(a - b))},
    {HELPER(pmullw), EACH(int16_t, a * b)}, {HELPER(pmulhw), EACH(int16_t, (a * b - ((a * b) & 0xFFFF)) / 65536)}, {HELPER(pmulhuw), EACH(uint16_t, a * b / 65536)},
    {HELPER(pmaddwd), [](uint64_t d, uint64_t s) {
        uint64_t r = 0;
        for (unsigned n = 0; n < 2; ++n) r |= cut<int32_t>(lane<int16_t>(d, 2 * n) * lane<int16_t>(s, 2 * n) + lane<int16_t>(d, 2 * n + 1) * lane<int16_t>(s, 2 * n + 1), n);
        return r;
    }},
    {HELPER(pcmpeqb), EACH(uint8_t, a == b ? -1 : 0)}, {HELPER(pcmpeqw), EACH(uint16_t, a == b ? -1 : 0)}, {HELPER(pcmpeqd), EACH(uint32_t, a == b ? -1 : 0)},
    {HELPER(pcmpgtb), EACH(int8_t, a > b ? -1 : 0)}, {HELPER(pcmpgtw), EACH(int16_t, a > b ? -1 : 0)}, {HELPER(pcmpgtd), EACH(int32_t, a > b ? -1 : 0)},
    {HELPER(pand), EACH(uint8_t, a & b)}, {HELPER(pandn), EACH(uint8_t, (255 - a) & b)}, {HELPER(por), EACH(uint8_t, a + b - (a & b))}, {HELPER(pxor), EACH(uint8_t, a + b - 2 * (a & b))},
    {HELPER(psllw), left<uint16_t>}, {HELPER(pslld), left<uint32_t>}, {HELPER(psllq), left64}, {HELPER(psrlw), right<uint16_t>}, {HELPER(psrld), right<uint32_t>}, {HELPER(psrlq), right64},
    {HELPER(psraw), right_signed<int16_t>}, {HELPER(psrad), right_signed<int32_t>},
    {HELPER(packsswb), pack<int16_t, int8_t>}, {HELPER(packssdw), pack<int32_t, int16_t>}, {HELPER(packuswb), pack<int16_t, uint8_t>},
    {HELPER(punpcklbw), unpack<uint8_t, false>}, {HELPER(punpcklwd), unpack<uint16_t, false>}, {HELPER(punpckldq), unpack<uint32_t, false>},
    {HELPER(punpckhbw), unpack<uint8_t, true>}, {HELPER(punpckhwd), unpack<uint16_t, true>}, {HELPER(punpckhdq), unpack<uint32_t, true>},
    {HELPER(pavgb), EACH(uint8_t, (a + b + 1) / 2)}, {HELPER(pavgw), EACH(uint16_t, (a + b + 1) / 2)},
    {HELPER(pminub), EACH(uint8_t, a < b ? a : b)}, {HELPER(pmaxub), EACH(uint8_t, a < b ? b : a)}, {HELPER(pminsw), EACH(int16_t, a < b ? a : b)}, {HELPER(pmaxsw), EACH(int16_t, a < b ? b : a)},
    {HELPER(psadbw), [](uint64_t d, uint64_t s) {
        int64_t sum = 0;
        for (unsigned n = 0; n < 8; ++n) { const int64_t v = lane<uint8_t>(d, n) - lane<uint8_t>(s, n); sum += v < 0 ? -v : v; }
        return uint64_t(sum);
    }},
};

TEST_CASE(two_operands) {
    CHECK_EQ(std::size(kCases), size_t(52));                                                 // every instruction of the form d = d op s
    for (const Case& c : kCases) {
        Compare compare(c.name);
        for (const uint64_t d : integers()) for (const uint64_t s : integers()) compare(d, s, c.helper(d, s), c.expected(d, s));
        Random random{1};
        for (int n = 0; n < 20000; ++n) {
            const uint64_t d = any_integer(random), s = n & 1 ? any_integer(random) : random.below(70);      // the small ones are counts of shifts
            compare(d, s, c.helper(d, s), c.expected(d, s));
        }
    }
}

// On paper, for whoever does not trust the loops above either.
TEST_CASE(known) {
    CHECK_EQ(mmx_pmaddwd(0x8000800080008000u, 0x8000800080008000u), 0x8000000080000000u);
    CHECK_EQ(mmx_paddsw(0x7FFF800012347FFFu, 0x0001FFFF11110000u), 0x7FFF800023457FFFu);
    CHECK_EQ(mmx_packuswb(0x01000080FFFF00FFu, 0x7FFF800000010000u), 0xFF000100FF8000FFu);
    CHECK_EQ(mmx_packssdw(0x8000000000008000u, 0xFFFF8000FFFF7FFFu), 0x8000800080007FFFu);
    CHECK_EQ(mmx_punpcklbw(0x8877665544332211u, 0x00000000DDCCBBAAu), 0xDD44CC33BB22AA11u);
    CHECK_EQ(mmx_psraw(0x8000FFFE7FFF0001u, 0x100000000u), 0xFFFFFFFF00000000u);              // the count is all 64 bits
    CHECK_EQ(mmx_psadbw(0xFF00FF00FF00FF00u, 0x00FF00FF00FF00FFu), 2040u);
    CHECK_EQ(mmx_pavgb(0x00FF01FF00000000u, 0x01FF02FE00000000u), 0x01FF02FF00000000u);
}

template <unsigned Order> uint64_t shuffled(uint64_t s) { return mmx_pshufw<Order>(s); }
template <size_t... I> constexpr std::array<uint64_t (*)(uint64_t), 256> all_orders(std::index_sequence<I...>) { return {&shuffled<unsigned(I)>...}; }
TEST_CASE(orders) {
    static constexpr auto kOrders = all_orders(std::make_index_sequence<256>());
    Compare compare("pshufw");
    for (unsigned order = 0; order < 256; ++order) {
        for (const uint64_t s : {0x4444333322221111ull, 0xFFFF00007FFF8000ull}) {
            uint64_t want = 0;
            for (unsigned n = 4; n-- > 0;) want = want * 65536 + uint64_t(lane<uint16_t>(s, order >> 2 * n & 3));
            compare(order, s, kOrders[order](s), want);
        }
    }
}

TEST_CASE(words_and_masks) {
    const uint64_t v = 0x8001FFFE7FFF1234u;
    CHECK_EQ(mmx_pextrw<0>(v), 0x1234u);
    CHECK_EQ(mmx_pextrw<1>(v), 0x7FFFu);
    CHECK_EQ(mmx_pextrw<2>(v), 0xFFFEu);                                                     // without its sign
    CHECK_EQ(mmx_pextrw<7>(v), 0x8001u);                                                     // of the immediate two bits count
    CHECK_EQ(mmx_pinsrw<0>(v, 0xABCD9876u), 0x8001FFFE7FFF9876u);
    CHECK_EQ(mmx_pinsrw<1>(v, 0xABCD9876u), 0x8001FFFE98761234u);
    CHECK_EQ(mmx_pinsrw<2>(v, 0xABCD9876u), 0x800198767FFF1234u);
    CHECK_EQ(mmx_pinsrw<255>(v, 0xABCD9876u), 0x9876FFFE7FFF1234u);
    Compare compare("pmovmskb");
    Random random{2};
    for (uint32_t mask = 0; mask < 256; ++mask) {
        uint64_t s = random.next();
        for (unsigned n = 0; n < 8; ++n) s = (s & ~(0x80ull << 8 * n)) | uint64_t(mask >> n & 1) << (8 * n + 7);
        compare(s, 0, mmx_pmovmskb(s), mask);
    }
}

struct Bed {
    std::vector<uint8_t> memory = std::vector<uint8_t>(64, 0xEE);
    FunctionTable functions;
    Machine machine;
    X86Context ctx;
    Bed() { x86_init(ctx, memory.data(), functions, machine); }
};

TEST_CASE(masked_store) {
    Bed b;
    Compare compare("maskmovq");
    for (uint32_t mask = 0; mask < 256; ++mask) {
        uint64_t s = 0x7F7F7F7F7F7F7F7Fu, want = 0;                                          // the lower seven bits of a mask byte do not count
        for (unsigned n = 0; n < 8; ++n) {
            if (mask >> n & 1) s |= 0x80ull << 8 * n;
            want |= uint64_t((mask >> n & 1) ? n + 1 : 0xEE) << 8 * n;
        }
        const uint32_t at = 3 + mask % 40;
        std::memset(b.memory.data(), 0xEE, b.memory.size());
        mmx_maskmovq(b.ctx, b.memory.data(), at, 0x0807060504030201u, s);
        compare(mask, at, x86_ram_load<uint64_t>(b.memory.data(), at), want);
        CHECK(b.memory[at - 1] == 0xEE && b.memory[at + 8] == 0xEE);
    }
}

// What the x87 unit sees of it: stack pointer 0 and no empty register, until emms; and then a stack that takes eight values again.
TEST_CASE(state) {
    Bed b;
    x87_push(b.ctx, 1.5);
    x87_fild64(b.ctx, -3);
    CHECK(b.ctx.ftop == 6 && b.ctx.fempty == 0x3F && b.ctx.fint != 0 && b.ctx.fmmx == 0);
    b.ctx.st[5].mm = 0x0123456789ABCDEFu;
    mmx_use(b.ctx);
    CHECK(b.ctx.ftop == 0 && b.ctx.fempty == 0 && b.ctx.fint == 0 && b.ctx.fmmx == 1);
    uint8_t image[kFxsaveBytes];
    x87_fxsave(b.ctx, image);
    CHECK(image[4] == 0xFF && x86_ram_load<uint64_t>(image, 0x20 + 5 * 16) == 0x0123456789ABCDEFu && x86_ram_load<uint16_t>(image, 0x20 + 5 * 16 + 8) == 0xFFFF);
    x87_emms(b.ctx);
    CHECK(b.ctx.fempty == 0xFF && b.ctx.fmmx == 0);
    for (int n = 0; n < 8; ++n) x87_push(b.ctx, n);
    CHECK_EQ(b.ctx.fsw & X87_SF, 0u);
    for (int n = 8; n-- > 0;) { CHECK(x87_get(b.ctx, 0) == n); x87_pop(b.ctx); }
}

}  // namespace

TEST_MAIN_BEGIN
RUN(two_operands);
RUN(known);
RUN(orders);
RUN(words_and_masks);
RUN(masked_store);
RUN(state);
TEST_MAIN_END
