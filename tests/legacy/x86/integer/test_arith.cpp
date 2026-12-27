// Arithmetic, multiply and divide, bits, decimal adjustment.
#include "ops.hpp"

using namespace ops_test;

// The exact result as a signed and as an unsigned number says CF and OF, the lowest digit says AF.
template <class T> static void arithmetic() {
    constexpr int kBits = sizeof(T) * 8;
    const int64_t top = int64_t(1) << kBits, half = top / 2;
    Compare add("add"), adc("adc"), sub("sub"), sbb("sbb"), inc("inc"), dec("dec"), neg("neg"), logic("logic");
    const auto expect = [&](int64_t is_signed, int64_t is_unsigned, int digit, T& r) {
        r = T(uint64_t(is_unsigned));
        X86Flags w;
        w.cf = is_unsigned < 0 || is_unsigned >= top;
        w.of = is_signed < -half || is_signed >= half;
        w.af = digit < 0 || digit > 15;
        set_result<T>(w, r);
        return w;
    };
    for (const T a : corners<T>())
        for (const T b : corners<T>())
            for (const uint32_t before : {0u, uint32_t(X86_ARITHMETIC)}) {
                const int c = before & 1;
                const int64_t ua = a, ub = b, sa = value_of<T>(a), sb = value_of<T>(b);
                const int da = a & 15, db = b & 15;
                T r;
                X86Flags f = unpack(before), w = expect(sa + sb, ua + ub, da + db, r);
                T got = x86_add<X86_ARITHMETIC, T>(f, a, b);
                add(a, b, before, got, f, r, w);
                f = unpack(before); w = expect(sa + sb + c, ua + ub + c, da + db + c, r);
                got = x86_adc<X86_ARITHMETIC, T>(f, a, b);
                adc(a, b, before, got, f, r, w);
                f = unpack(before); w = expect(sa - sb, ua - ub, da - db, r);
                got = x86_sub<X86_ARITHMETIC, T>(f, a, b);
                sub(a, b, before, got, f, r, w);
                f = unpack(before); w = expect(sa - sb - c, ua - ub - c, da - db - c, r);
                got = x86_sbb<X86_ARITHMETIC, T>(f, a, b);
                sbb(a, b, before, got, f, r, w);
                f = unpack(before); w = expect(sa + 1, ua + 1, da + 1, r);
                w.cf = uint32_t(c);                                                              // inc and dec leave CF
                got = x86_inc<X86_ARITHMETIC, T>(f, a);
                inc(a, 1, before, got, f, r, w);
                f = unpack(before); w = expect(sa - 1, ua - 1, da - 1, r);
                w.cf = uint32_t(c);
                got = x86_dec<X86_ARITHMETIC, T>(f, a);
                dec(a, 1, before, got, f, r, w);
                f = unpack(before); w = expect(-sa, -ua, -da, r);
                got = x86_neg<X86_ARITHMETIC, T>(f, a);
                neg(a, 0, before, got, f, r, w);
                f = unpack(before); w = {};
                set_result<T>(w, T(a & b));
                got = x86_logic<X86_ARITHMETIC, T>(f, T(a & b));
                logic(a, b, before, got, f, T(a & b), w);
            }
}

// A helper changes the flags of its mask and no other.
template <uint32_t N> static void one_mask() {
    X86Flags all = unpack(0);
    x86_sub<X86_ARITHMETIC, uint32_t>(all, 3, 0x80000009u);
    X86Flags f = unpack(~pack(all) & X86_ARITHMETIC);
    x86_sub<N, uint32_t>(f, 3, 0x80000009u);
    CHECK_EQ(pack(f), (~pack(all) & X86_ARITHMETIC & ~N) | (pack(all) & N));
    all = unpack(0);
    x86_shl<X86_ARITHMETIC, uint8_t>(all, 0xC1, 1);
    f = unpack(~pack(all) & X86_ARITHMETIC);
    x86_shl<N, uint8_t>(f, 0xC1, 1);
    CHECK_EQ(pack(f), (~pack(all) & X86_ARITHMETIC & ~N) | (pack(all) & N));
}
TEST_CASE(arith) {
    arithmetic<uint8_t>(); arithmetic<uint16_t>(); arithmetic<uint32_t>();
    one_mask<0>(); one_mask<X86_CF>(); one_mask<X86_PF>(); one_mask<X86_AF>(); one_mask<X86_ZF>(); one_mask<X86_SF>(); one_mask<X86_OF>(); one_mask<X86_ZF | X86_CF>();
}

// Multiplied as on paper: the magnitudes, one bit of `b` after the other, and the sign at the end.
template <class T> static int64_t product(int64_t a, int64_t b) {
    uint64_t x = uint64_t(a < 0 ? -a : a), y = uint64_t(b < 0 ? -b : b), sum = 0;
    for (; y; y >>= 1, x <<= 1) if (y & 1) sum += x;
    return int64_t((a < 0) != (b < 0) ? 0 - sum : sum);
}
template <class T> static void put_pair(X86Context& ctx, T low, T high) {
    ctx.eax.u32 = 0xEEEEEEEE; ctx.edx.u32 = 0xDDDDDDDD;
    if (sizeof(T) == 1) ctx.eax.u16 = uint16_t(high * 256 + low);
    if (sizeof(T) == 2) { ctx.eax.u16 = uint16_t(low); ctx.edx.u16 = uint16_t(high); }
    if (sizeof(T) == 4) { ctx.eax.u32 = low; ctx.edx.u32 = high; }
}
template <class T> static void multiply() {
    constexpr int kBits = sizeof(T) * 8;
    Bed bed;
    Compare mul("mul"), imul("imul"), imul2("imul r, r/m");
    for (const T a : corners<T>())
        for (const T b : corners<T>()) {
            const uint32_t before = X86_SF | X86_AF;
            const auto low_and_high = [&](uint64_t r, X86Context& want) { put_pair<T>(want, T(r), T(r >> kBits)); };
            Bed want;
            X86Flags f = unpack(before), w = f;
            put_pair<T>(bed.ctx, a, T(0x5A));
            x86_mul<X86_ARITHMETIC, T>(f, bed.ctx, b);
            uint64_t r = uint64_t(product<T>(a, b));
            low_and_high(r, want.ctx);
            w.cf = w.of = (r >> kBits) != 0;
            mul(uint32_t(a), b, before, bed.ctx.eax.u32, f, want.ctx.eax.u32, w);
            CHECK_EQ(bed.ctx.edx.u32, want.ctx.edx.u32);
            f = unpack(before);
            put_pair<T>(bed.ctx, a, T(0x5A));
            x86_imul<X86_ARITHMETIC, T>(f, bed.ctx, b);
            const int64_t s = product<T>(value_of<T>(a), value_of<T>(b)), half = int64_t(1) << (kBits - 1);
            low_and_high(uint64_t(s), want.ctx);
            w.cf = w.of = s < -half || s >= half;
            imul(uint32_t(a), b, before, bed.ctx.eax.u32, f, want.ctx.eax.u32, w);
            CHECK_EQ(bed.ctx.edx.u32, want.ctx.edx.u32);
            f = unpack(before);
            const T got = x86_imul<X86_ARITHMETIC, T>(f, a, b);
            imul2(a, b, before, got, f, T(uint64_t(s)), w);
        }
}

// Divided as on paper, bit by bit.
static uint64_t long_division(uint64_t a, uint64_t by, uint64_t& rest) {
    uint64_t q = 0;
    rest = 0;
    for (int n = 63; n >= 0; --n) {
        rest = rest * 2 + (a >> n & 1);
        q *= 2;
        if (rest >= by) { rest -= by; ++q; }
    }
    return q;
}
template <class T> static void divide() {
    constexpr int kBits = sizeof(T) * 8;
    const uint64_t half = uint64_t(1) << (kBits - 1);
    Bed bed, want;
    int wrong = 0, faults = 0, done = 0;
    for (const T high : corners<T>())
        for (const T low : corners<T>())
            for (const T by : corners<T>())
                for (const bool is_signed : {false, true}) {
                    put_pair<T>(bed.ctx, low, high);
                    put_pair<T>(want.ctx, low, high);
                    uint64_t a = uint64_t(high) << kBits | low, rest = 0, q = 0;
                    const bool minus = is_signed && value_of<T>(high) < 0, by_minus = is_signed && value_of<T>(by) < 0;
                    if (minus) a = kBits == 32 ? 0 - a : (uint64_t(1) << 2 * kBits % 64) - a;
                    const uint64_t d = by_minus ? uint64_t(-value_of<T>(by)) : uint64_t(by);
                    uint32_t status = 0;
                    if (!d) status = kStatusIntegerDivideByZero;
                    else {
                        q = long_division(a, d, rest);
                        const uint64_t most = !is_signed ? half * 2 - 1 : minus != by_minus ? half : half - 1;
                        if (q > most) status = kStatusIntegerOverflow;
                        else put_pair<T>(want.ctx, T(minus != by_minus ? 0 - q : q), T(minus ? 0 - rest : rest));
                    }
                    const uint32_t got = is_signed ? x86_idiv<T>(bed.ctx, by) : x86_div<T>(bed.ctx, by);
                    ++(status ? faults : done);
                    if (got == status && bed.ctx.eax.u32 == want.ctx.eax.u32 && bed.ctx.edx.u32 == want.ctx.edx.u32) continue;
                    if (++wrong <= 5)
                        std::printf("  %s, %d bits: %X:%X by %X: %08X %X:%X, expected %08X %X:%X\n", is_signed ? "idiv" : "div", kBits, unsigned(high), unsigned(low), unsigned(by), unsigned(got), unsigned(bed.ctx.edx.u32),
                                    unsigned(bed.ctx.eax.u32), unsigned(status), unsigned(want.ctx.edx.u32), unsigned(want.ctx.eax.u32));
                }
    CHECK_EQ(wrong, 0);
    CHECK(faults > 100 && done > 100);
}
TEST_CASE(muldiv) {
    multiply<uint8_t>(); multiply<uint16_t>(); multiply<uint32_t>();
    divide<uint8_t>(); divide<uint16_t>(); divide<uint32_t>();
}

template <class T> static void one_bit() {
    constexpr int kBits = sizeof(T) * 8;
    Compare bt("bt"), bts("bts"), btr("btr"), btc("btc"), bsf("bsf"), bsr("bsr");
    for (const T a : corners<T>())
        for (const uint32_t before : {0u, uint32_t(X86_ARITHMETIC)}) {
            for (const uint32_t index : {0u, 1u, 7u, 8u, 15u, 16u, 31u, 32u, 47u, 0xFFFFFFFFu}) {
                uint64_t weight = 1;
                for (uint32_t n = 0; n < index % kBits; ++n) weight *= 2;
                const bool set = a / weight % 2 != 0;
                X86Flags f = unpack(before), w = f;
                w.cf = set;
                x86_bt<X86_ARITHMETIC, T>(f, a, index);
                bt(a, index, before, a, f, a, w);
                f = unpack(before);
                T got = x86_bts<X86_ARITHMETIC, T>(f, a, index);
                bts(a, index, before, got, f, T(set ? a : a + weight), w);
                f = unpack(before);
                got = x86_btr<X86_ARITHMETIC, T>(f, a, index);
                btr(a, index, before, got, f, T(set ? a - weight : a), w);
                f = unpack(before);
                got = x86_btc<X86_ARITHMETIC, T>(f, a, index);
                btc(a, index, before, got, f, T(set ? a - weight : a + weight), w);
            }
            int first = -1, last = -1;
            for (int n = 0; n < kBits; ++n) if (uint64_t(a) >> n & 1) { if (first < 0) first = n; last = n; }
            X86Flags f = unpack(before), w = f;
            w.zf = a == 0;
            T got = x86_bsf<X86_ARITHMETIC, T>(f, T(0x5A5A), a);
            bsf(a, 0, before, got, f, a ? T(first) : T(0x5A5A), w);                                // nothing found: the destination stays
            f = unpack(before);
            got = x86_bsr<X86_ARITHMETIC, T>(f, T(0x5A5A), a);
            bsr(a, 0, before, got, f, a ? T(last) : T(0x5A5A), w);
        }
}
TEST_CASE(bits) {
    one_bit<uint16_t>(); one_bit<uint32_t>();
    int wrong = 0;
    for (const int64_t index : {int64_t(0), int64_t(15), int64_t(16), int64_t(31), int64_t(32), int64_t(100), int64_t(32767), int64_t(-1), int64_t(-16), int64_t(-17), int64_t(-32), int64_t(-33), int64_t(-32768)}) {
        const auto floor = [](int64_t a, int64_t by) { return a >= 0 ? a / by : -((-a + by - 1) / by); };
        wrong += x86_bit_address<uint32_t>(0x10000, uint32_t(index)) != uint32_t(0x10000 + 4 * floor(index, 32));
        wrong += x86_bit_address<uint16_t>(0x10000, uint16_t(index)) != uint32_t(0x10000 + 2 * floor(index, 16));
    }
    CHECK_EQ(wrong, 0);
}

static uint8_t digits(int v) { return uint8_t(v / 10 * 16 + v % 10); }
TEST_CASE(decimal) {
    Bed bed;
    X86Context& c = bed.ctx;
    int wrong = 0;
    for (int a = 0; a < 100; ++a)
        for (int b = 0; b < 100; ++b)
            for (int carry = 0; carry < 2; ++carry) {
                X86Flags f, w;
                f.cf = uint32_t(carry);
                c.eax.u32 = 0xAABBCC00u | x86_adc<X86_ARITHMETIC, uint8_t>(f, digits(a), digits(b));
                x86_daa<X86_ARITHMETIC>(f, c);
                const int sum = a + b + carry, rest = a - b - carry;
                set_result<uint8_t>(w, digits(sum % 100));
                wrong += c.eax.u32 != (0xAABBCC00u | digits(sum % 100)) || f.cf != uint32_t(sum >= 100) || f.zf != w.zf || f.sf != w.sf || f.pf != w.pf;
                f = {};
                f.cf = uint32_t(carry);
                c.eax.u32 = 0xAABBCC00u | x86_sbb<X86_ARITHMETIC, uint8_t>(f, digits(a), digits(b));
                x86_das<X86_ARITHMETIC>(f, c);
                set_result<uint8_t>(w, digits((rest + 100) % 100));
                wrong += c.eax.u32 != (0xAABBCC00u | digits((rest + 100) % 100)) || f.cf != uint32_t(rest < 0) || f.zf != w.zf || f.sf != w.sf || f.pf != w.pf;
            }
    CHECK_EQ(wrong, 0);
    for (int a = 0; a < 10; ++a)
        for (int b = 0; b < 10; ++b) {                                                             // one digit in al, the next in ah
            X86Flags f;
            c.eax.u32 = 0xAABB0400u | x86_add<X86_ARITHMETIC, uint8_t>(f, uint8_t(a), uint8_t(b));
            x86_aaa<X86_ARITHMETIC>(f, c);
            const uint32_t over = a + b > 9, under = a < b;
            wrong += c.eax.u32 != (0xAABB0400u + over * 256 + uint32_t(a + b) % 10) || f.cf != over || f.af != over;
            f = {};
            c.eax.u32 = 0xAABB0400u | x86_sub<X86_ARITHMETIC, uint8_t>(f, uint8_t(a), uint8_t(b));
            x86_aas<X86_ARITHMETIC>(f, c);
            wrong += c.eax.u32 != (0xAABB0400u - under * 256 + uint32_t(a - b + 10) % 10) || f.cf != under || f.af != under;
        }
    CHECK_EQ(wrong, 0);
    for (int v = 0; v < 65536; v += 7)
        for (const int by : {10, 16, 7}) {
            X86Flags f, w;
            c.eax.u32 = 0xAABB0000u | uint32_t(v);
            x86_aam<X86_ARITHMETIC>(f, c, uint8_t(by));
            set_result<uint8_t>(w, uint8_t(v % 256 % by));
            wrong += c.eax.u32 != (0xAABB0000u | uint32_t(v % 256 / by * 256 + v % 256 % by)) || f.zf != w.zf || f.sf != w.sf || f.pf != w.pf;
            c.eax.u32 = 0xAABB0000u | uint32_t(v);
            x86_aad<X86_ARITHMETIC>(f, c, uint8_t(by));
            const int al = (v % 256 + v / 256 * by) % 256;
            set_result<uint8_t>(w, uint8_t(al));
            wrong += c.eax.u32 != (0xAABB0000u | uint32_t(al)) || f.zf != w.zf || f.sf != w.sf || f.pf != w.pf;
        }
    CHECK_EQ(wrong, 0);
    // das: the first step borrows and the second does not run. 0x00 with AF: 0xFA, and CF.
    X86Flags f;
    f.af = 1;
    c.eax.u32 = 0;
    x86_das<X86_ARITHMETIC>(f, c);
    CHECK(c.eax.u32 == 0xFA && f.cf == 1 && f.af == 1);
}

TEST_MAIN_BEGIN
    RUN(arith);
    RUN(muldiv);
    RUN(bits);
    RUN(decimal);
TEST_MAIN_END
