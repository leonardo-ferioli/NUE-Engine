// Numbers of 128 bits: carries between two registers (adcs, sbcs), long products, and division, which the compiler leaves to a function.
#include "subject.hpp"

namespace {

using Wide = unsigned __int128;
using Signed = __int128;

Wide make(uint64_t high, uint64_t low) { return Wide(high) << 64 | low; }
NOINLINE Wide plus(Wide a, Wide b) { return a + b; }
NOINLINE Wide minus(Wide a, Wide b) { return a - b; }
NOINLINE Wide times(Wide a, Wide b) { return a * b; }
NOINLINE Wide over(Wide a, Wide b) { return a / b; }
NOINLINE Wide rest(Wide a, Wide b) { return a % b; }
NOINLINE Signed over_signed(Signed a, Signed b) { return a / b; }
NOINLINE Signed rest_signed(Signed a, Signed b) { return a % b; }
NOINLINE Wide left(Wide a, uint32_t n) { return a << n; }
NOINLINE Wide right(Wide a, uint32_t n) { return a >> n; }
NOINLINE Signed right_signed(Signed a, uint32_t n) { return a >> n; }
NOINLINE uint32_t orders(Wide a, Wide b) { return uint32_t(a < b) | uint32_t(a > b) << 1 | uint32_t(a <= b) << 2 | uint32_t(a == b) << 3; }
NOINLINE uint32_t orders_signed(Signed a, Signed b) { return uint32_t(a < b) | uint32_t(a > b) << 1 | uint32_t(a >= b) << 2 | uint32_t(a != b) << 3; }
NOINLINE uint64_t high_product(uint64_t a, uint64_t b) { return uint64_t(Wide(a) * b >> 64); }
NOINLINE int64_t high_product_signed(int64_t a, int64_t b) { return int64_t(Signed(a) * b >> 64); }
void add(Sum& sum, Wide v) { sum.add(uint64_t(v)); sum.add(uint64_t(v >> 64)); }

// A number of 512 bits, as cryptography adds them: a carry that goes through four additions.
struct Long { uint64_t part[8]; };
NOINLINE uint32_t add_long(Long& to, const Long& a, const Long& b) {
    uint32_t carry = 0;
    for (int n = 0; n < 8; ++n) {
        const Wide v = Wide(a.part[n]) + b.part[n] + carry;
        to.part[n] = uint64_t(v);
        carry = uint32_t(v >> 64);
    }
    return carry;
}
NOINLINE uint32_t sub_long(Long& to, const Long& a, const Long& b) {
    uint32_t borrow = 0;
    for (int n = 0; n < 8; ++n) {
        const Wide v = Wide(a.part[n]) - b.part[n] - borrow;
        to.part[n] = uint64_t(v);
        borrow = uint32_t(v >> 64) & 1;
    }
    return borrow;
}

}  // namespace

SUBJECT(wide) {
    constexpr uint64_t kParts[] = {0, 1, 2, 0x7FFFFFFFFFFFFFFF, 0x8000000000000000, 0xFFFFFFFFFFFFFFFF, 0x123456789ABCDEF0};
    Sum sums, products, quotients, shifts, high;
    uint32_t less = 0;
    for (const uint64_t a : kParts) for (const uint64_t b : kParts) for (const uint64_t c : kParts) for (const uint64_t d : kParts) {
        const Wide x = make(a, b), y = make(c, d);
        add(sums, plus(x, y));
        add(sums, minus(x, y));
        add(products, times(x, y));
        less = less * 31 + orders(x, y);
        less = less * 31 + orders_signed(Signed(x), Signed(y));
        if (y != 0 && y != ~Wide(0)) {
            add(quotients, over(x, y));
            add(quotients, rest(x, y));
            add(quotients, Wide(over_signed(Signed(x), Signed(y))));
            add(quotients, Wide(rest_signed(Signed(x), Signed(y))));
        }
    }
    for (const uint64_t a : kParts) for (const uint64_t b : kParts) {
        for (uint32_t n = 0; n < 128; n += 9) {
            add(shifts, left(make(a, b), n));
            add(shifts, right(make(a, b), n));
            add(shifts, Wide(right_signed(Signed(make(a, b)), n)));
        }
        high.add(high_product(a, b));
        high.add(uint64_t(high_product_signed(int64_t(a), int64_t(b))));
    }
    say("sums %lx, products %lx, quotients %lx\n", sums.value, products.value, quotients.value);
    say("shifts %lx, high halves %lx, orders %x\n", shifts.value, high.value, less);

    Random random(5);
    Sum longs;
    uint32_t carries = 0;
    for (int round = 0; round < 200; ++round) {
        Long a, b, c, d;
        for (int n = 0; n < 8; ++n) a.part[n] = round % 5 == 0 ? ~uint64_t(0) : random.next64(), b.part[n] = round % 7 == 0 ? (n == 0) : random.next64();
        carries = carries * 2 + add_long(c, a, b);
        carries = carries * 3 + sub_long(d, a, b);
        for (int n = 0; n < 8; ++n) longs.add(c.part[n]), longs.add(d.part[n]);
    }
    say("512 bits %lx, carries %x\n", longs.value, carries);
}
