// Small programs of the kind that every library has: sorting, packing, long numbers, text.
#include "subject.hpp"

namespace {

template <class T, class Less> NOINLINE void sort(T* v, uint32_t count, Less less) {    // heapsort
    const auto sink = [&](uint32_t at, uint32_t end) {
        for (;;) {
            uint32_t child = 2 * at + 1;
            if (child >= end) return;
            if (child + 1 < end && less(v[child], v[child + 1])) ++child;
            if (!less(v[at], v[child])) return;
            const T t = v[at];
            v[at] = v[child], v[child] = t;
            at = child;
        }
    };
    for (uint32_t n = count / 2; n--;) sink(n, count);
    for (uint32_t end = count; end-- > 1;) {
        const T t = v[0];
        v[0] = v[end], v[end] = t;
        sink(0, end);
    }
}
struct Entry { char name[12]; uint16_t weight; int8_t kind; float price; };
bool by_name(const Entry& a, const Entry& b) {
    for (uint32_t n = 0; n < sizeof a.name; ++n) if (a.name[n] != b.name[n]) return a.name[n] < b.name[n];
    return a.weight < b.weight;
}

// A packer that looks for what was there before: a byte with eight flags, then a byte or (distance, length) in two.
NOINLINE uint32_t pack(const uint8_t* from, uint32_t size, uint8_t* to) {
    static uint16_t last[4096];
    for (uint16_t& v : last) v = 0;
    uint32_t in = 0, out = 0, flags = 0, bit = 8;
    while (in < size) {
        if (bit == 8) flags = out++, to[flags] = 0, bit = 0;
        uint32_t length = 0, distance = 0;
        if (in + 3 < size) {
            const uint32_t hash = (from[in] * 33u ^ from[in + 1] * 1057u ^ from[in + 2] * 7u) & 4095, candidate = last[hash];
            if (candidate && in - (candidate - 1) <= 4095) {
                distance = in - (candidate - 1);
                while (length < 18 && in + length < size && from[in + length - distance] == from[in + length]) ++length;
            }
            last[hash] = uint16_t(in + 1);
        }
        if (length >= 3) {
            to[flags] |= uint8_t(1 << bit);
            to[out++] = uint8_t(distance);
            to[out++] = uint8_t(distance >> 8 << 4 | (length - 3));
            in += length;
        } else {
            to[out++] = from[in++];
        }
        ++bit;
    }
    return out;
}
NOINLINE uint32_t unpack(const uint8_t* from, uint32_t size, uint8_t* to) {
    uint32_t out = 0;
    for (uint32_t in = 0; in < size;) {
        const uint32_t flags = from[in++];
        for (uint32_t bit = 0; bit < 8 && in < size; ++bit) {
            if (!(flags >> bit & 1)) { to[out++] = from[in++]; continue; }
            const uint32_t distance = from[in] | (from[in + 1] & 0xF0u) << 4, length = (from[in + 1] & 15u) + 3;
            in += 2;
            for (uint32_t n = 0; n < length; ++n, ++out) to[out] = to[out - distance];
        }
    }
    return out;
}
NOINLINE uint32_t base64(const uint8_t* from, uint32_t size, char* to) {
    static const char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t out = 0;
    for (uint32_t n = 0; n < size; n += 3) {
        const uint32_t v = uint32_t(from[n]) << 16 | (n + 1 < size ? from[n + 1] : 0u) << 8 | (n + 2 < size ? from[n + 2] : 0u);
        for (uint32_t k = 0; k < 4; ++k) to[out++] = n + k > size ? '=' : kLetters[v >> (18 - 6 * k) & 63];
    }
    to[out] = 0;
    return out;
}

// Numbers with many digits, nine in a word.
struct Long {
    uint32_t words[40] = {1};
    uint32_t used = 1;
    NOINLINE void times(uint32_t by) {
        uint64_t carry = 0;
        for (uint32_t n = 0; n < used; ++n) { carry += uint64_t(words[n]) * by; words[n] = uint32_t(carry % 1000000000); carry /= 1000000000; }
        if (carry) words[used++] = uint32_t(carry);
    }
    void text(char* to) const {
        bool any = false;
        for (uint32_t n = used; n--;) for (uint32_t ten = 100000000; ten; ten /= 10) {
            const uint32_t digit = words[n] / ten % 10;
            if (digit || any) *to++ = char('0' + digit), any = true;
        }
        *to = 0;
    }
};

NOINLINE uint32_t queens(uint32_t size, uint32_t columns, uint32_t left, uint32_t right) {
    uint32_t count = 0, free = ~(columns | left | right) & ((1u << size) - 1);
    if (columns == (1u << size) - 1) return 1;
    while (free) { const uint32_t one = free & (0 - free); free ^= one; count += queens(size, columns | one, (left | one) << 1, (right | one) >> 1); }
    return count;
}
NOINLINE uint32_t primes(uint32_t below) {
    static uint64_t sieve[20000 / 64 + 1];
    uint32_t count = 0;
    for (uint32_t n = 2; n < below; ++n) {
        if (sieve[n / 64] >> (n % 64) & 1) continue;
        ++count;
        for (uint32_t m = n * n; m < below; m += n) sieve[m / 64] |= uint64_t(1) << (m % 64);
    }
    return count;
}
NOINLINE double determinant(double (*m)[8]) {
    double r = 1;
    for (uint32_t k = 0; k < 8; ++k) {
        uint32_t best = k;
        for (uint32_t n = k + 1; n < 8; ++n) if (__builtin_fabs(m[n][k]) > __builtin_fabs(m[best][k])) best = n;
        if (best != k) { r = -r; for (uint32_t n = 0; n < 8; ++n) { const double t = m[k][n]; m[k][n] = m[best][n], m[best][n] = t; } }
        r *= m[k][k];
        for (uint32_t n = k + 1; n < 8; ++n) { const double f = m[n][k] / m[k][k]; for (uint32_t c = k; c < 8; ++c) m[n][c] -= f * m[k][c]; }
    }
    return r;
}

}  // namespace

SUBJECT(programs) {
    Random random(5);
    static uint32_t numbers[3000];
    for (uint32_t& v : numbers) v = random.next();
    sort(numbers, 3000, [](uint32_t a, uint32_t b) { return a < b; });
    Sum order;
    uint32_t wrong = 0;
    for (uint32_t n = 0; n < 3000; ++n) order.add(uint64_t(numbers[n])), wrong += n && numbers[n - 1] > numbers[n];
    static Entry entries[200];
    for (Entry& e : entries) {
        for (uint32_t n = 0; n < sizeof e.name; ++n) e.name[n] = n < 3 ? char('a' + random.next() % 5) : 0;
        e.weight = uint16_t(random.next()), e.kind = int8_t(random.next()), e.price = float(random.next() % 1000) * 0.25f;
    }
    sort(entries, 200, &by_name);
    for (const Entry& e : entries) order.add(uint64_t(e.weight)), order.add(uint64_t(int64_t(e.kind))), order.add(double(e.price));
    say("sorted %lx, %u wrong, %s to %s\n", order.value, wrong, entries[0].name, entries[199].name);

    static uint8_t plain[6000], packed[7000], again[6100];
    for (uint32_t n = 0; n < sizeof plain; ++n) plain[n] = n % 700 < 500 ? uint8_t("the quick brown fox "[n % 20]) : uint8_t(random.next() >> 28);
    const uint32_t size = pack(plain, sizeof plain, packed), back = unpack(packed, size, again);
    Sum bytes;
    for (uint32_t n = 0; n < size; ++n) bytes.add(uint64_t(packed[n]));
    for (uint32_t n = 0; n < sizeof plain; ++n) wrong += plain[n] != again[n];
    say("%u bytes in %u, %lx, back %u, %u wrong\n", uint32_t(sizeof plain), size, bytes.value, back, wrong);
    char text[400];
    for (uint32_t n = 0; n < 4; ++n) base64(plain + 498, 20 + n, text), say("%s ", text);
    Long factorial;
    for (uint32_t n = 2; n <= 100; ++n) factorial.times(n);
    factorial.text(text);
    say("\n%s\n", text);
    say("%u ways, %u primes\n", queens(8, 0, 0, 0), primes(20000));
    double m[8][8];
    for (auto& row : m) for (double& v : row) v = double(int32_t(random.next())) * 1e-9;
    say("%f\n", determinant(m));
}
