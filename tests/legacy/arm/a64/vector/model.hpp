// Advanced SIMD of ARMv8.0 one lane after the other, from the classes of encodings and the pseudocode of ARM's manual (DDI 0487: C4.1, C7.2). It shares no code and no
// table with the emitter: `step` says itself which words are instructions of the Cortex-A57. native.cpp holds it against a real processor.
#pragma once
#include "a64/vector/model_crypto.hpp"
#include "a64/vector/state.hpp"
#include "nue_legacy/arm/a64/simd/exact.h"

#include <algorithm>
#include <cstring>
#include <type_traits>

namespace vector_test {

namespace exact = nue::legacy::arm::a64_exact;
inline constexpr uint64_t kSaturated = 1u << 27;

class Machine {
public:
    Machine(uint32_t word, State& state) : w(word), s(state) {}
    // False: no instruction of this processor. The state is then as it was.
    bool run() {
        if ((w >> 31) != 0) return false;
        const uint32_t group = bits(28, 24);
        if (group == 0x0C && !u) return several_registers();
        if (group == 0x0D && !u) return one_lane();
        if (scalar && !q) return false;
        if (group == 0x0E || group == 0x1E) {
            if (!bits(21, 21)) return without_lanes();
            if (bits(10, 10)) return three_same();
            if (!bits(11, 11)) return three_different();
            switch (bits(20, 17)) {
                case 0: return two_registers();
                case 4: return size == 0 && !u && (scalar || q) && crypto_two();
                case 8: return across();
                default: return false;
            }
        }
        if (group == 0x0F || group == 0x1F) return !bits(10, 10) ? by_element() : bits(23, 23) ? false : bits(22, 19) ? shift() : !scalar && immediate();
        return false;
    }

private:
    const uint32_t w;
    State& s;
    uint32_t bits(int high, int low) const { return w >> low & ((2u << (high - low)) - 1); }
    const bool scalar = bits(28, 28), q = bits(30, 30), u = bits(29, 29), wide = bits(22, 22), a = bits(23, 23);
    const int size = int(bits(23, 22)), lane = 8 << size, count = scalar ? 1 : (q ? 128 : 64) / lane;
    U128& d() { return s.v[place(bits(4, 0))]; }
    U128 n() const { return s.v[place(bits(9, 5))]; }
    U128 m() const { return s.v[place(bits(20, 16))]; }

    template <class F> bool each(int lanes, int width, const F& f) {         // a new register: what no lane writes is 0
        U128 r = 0;
        for (int i = 0; i < lanes; ++i) put(r, width, i, uint64_t(f(i)));
        d() = r;
        return true;
    }
    template <class F> bool narrow(int width, const F& f) {                  // `width` is that of the results: the lower half, or with Q the upper one and the lower one stays
        const bool upper = q && !scalar;
        const int lanes = scalar ? 1 : 64 / width;
        U128 r = upper ? U128(uint64_t(d())) : 0;
        for (int i = 0; i < lanes; ++i) put(r, width, upper ? lanes + i : i, uint64_t(f(i)));
        d() = r;
        return true;
    }
    uint64_t saturated(I128 v, int width, bool is_unsigned) {
        const I128 most = is_unsigned ? (I128(1) << width) - 1 : (I128(1) << (width - 1)) - 1, least = is_unsigned ? 0 : -(I128(1) << (width - 1));
        if (v > most || v < least) s.fpsr |= kSaturated;
        return uint64_t(std::clamp(v, least, most));
    }
    static uint64_t ones(bool all) { return all ? ~uint64_t(0) : 0; }
    static I128 size_of(I128 v) { return v < 0 ? -v : v; }
    static U128 polynomial(uint64_t x, uint64_t y) {
        U128 r = 0;
        for (int bit = 0; bit < 64; ++bit) if (y >> bit & 1) r ^= U128(x) << bit;
        return r;
    }
    // To the left, or below 0 to the right, as if a lane had no end. More than 2^64 is as good as anything larger.
    static I128 shifted(I128 v, int by, bool rounded) {
        if (by < 0) return by < -100 ? (rounded || v >= 0 ? 0 : -1) : (v + (rounded ? I128(1) << (-by - 1) : 0)) >> -by;
        if (v == 0) return 0;
        return by >= 64 || (by >= 2 && size_of(v) >= I128(1) << 62) ? (v < 0 ? -1 : 1) * (I128(1) << 100) : v * (I128(1) << by);
    }

    // ---- copies, permutes, tables, ext, sha of three registers: bit 21 is 0
    bool without_lanes() {
        if (bits(15, 15)) return false;
        const uint32_t low = bits(11, 10);
        if (scalar) {
            if (u || size) return false;
            if (low == 0) return crypto_three();
            return low == 1 && bits(14, 11) == 0 && copy();
        }
        if (low == 2 && !u) return permute();
        if (size) return false;
        if (low & 1) return copy();
        if (u) return extract();
        return low == 0 && table();
    }
    bool copy() {
        const uint32_t field = bits(20, 16), which = bits(14, 11);
        if (!(field & 15)) return false;
        int log = 0;
        while (!(field >> log & 1)) ++log;
        const int width = 8 << log, index = int(field >> (log + 1)), lanes = scalar ? 1 : (q ? 128 : 64) / width;
        const uint32_t rd = bits(4, 0), rn = bits(9, 5);
        if (u) {
            if (scalar || !q) return false;
            put(d(), width, index, get(n(), width, int(which >> log)));
            return true;
        }
        const auto general = [&](uint32_t r) { return r == 31 ? 0 : r < 4 ? s.x[r] : throw std::runtime_error("these tests have no such register"); };
        switch (which) {
            case 0: {
                if (log == 3 && !q) return false;
                const uint64_t v = get(n(), width, index);
                return each(lanes, width, [&](int) { return v; });
            }
            case 1:
                if (log == 3 && !q) return false;
                return each(lanes, width, [&](int) { return general(rn); });
            case 3:
                if (!q) return false;
                put(d(), width, index, general(rn));
                return true;
            case 5: {
                if (log == 3 || (log == 2 && !q)) return false;
                const uint64_t v = uint64_t(number(get(n(), width, index), width, false));
                general(rd);
                s.x[rd] = q ? v : uint32_t(v);
                return true;
            }
            case 7:
                if ((log == 3) != q) return false;
                general(rd);
                s.x[rd] = get(n(), width, index);
                return true;
            default: return false;
        }
    }
    bool permute() {
        const uint32_t op = bits(14, 12);
        if (size == 3 && !q) return false;
        const U128 x = n(), y = m();
        const auto pair = [&](int k) { return k < count ? get(x, lane, k) : get(y, lane, k - count); };
        const int second = op >> 2 & 1;
        switch (op & 3) {
            case 1: return each(count, lane, [&](int i) { return pair(2 * i + second); });
            case 2: return each(count, lane, [&](int i) { return get(i & 1 ? y : x, lane, (i & ~1) + second); });
            case 3: return each(count, lane, [&](int i) { return get(i & 1 ? y : x, lane, second * count / 2 + i / 2); });
            default: return false;
        }
    }
    bool extract() {
        const int from = int(bits(14, 11)), bytes = q ? 16 : 8;
        if (from >= bytes) return false;
        const U128 x = n(), y = m();
        return each(bytes, 8, [&](int i) { return from + i < bytes ? get(x, 8, from + i) : get(y, 8, from + i - bytes); });
    }
    bool table() {
        const int bytes = 16 * (int(bits(14, 13)) + 1);
        const bool keeps = bits(12, 12);
        const U128 which = m(), old = d();
        uint8_t all[64] = {};
        for (int i = 0; i < bytes; ++i) all[i] = uint8_t(get(s.v[place((bits(9, 5) + uint32_t(i / 16)) & 31)], 8, i & 15));
        return each(q ? 16 : 8, 8, [&](int i) { const uint64_t k = get(which, 8, i); return k < uint64_t(bytes) ? all[k] : keeps ? get(old, 8, i) : 0; });
    }

    // ---- three registers with lanes of one size
    bool three_same() {
        const uint32_t op = bits(15, 11);
        if (op >= 24) return numbers_three(op & 7);
        const U128 x = n(), y = m(), z = d();
        if (op == 3) {
            if (scalar) return false;
            U128 r = 0;
            switch (uint32_t(u) << 2 | uint32_t(size)) {
                case 0: r = x & y; break;
                case 1: r = x & ~y; break;
                case 2: r = x | y; break;
                case 3: r = x | ~y; break;
                case 4: r = x ^ y; break;
                case 5: r = (x & z) | (y & ~z); break;
                case 6: r = (x & y) | (z & ~y); break;
                default: r = (x & ~y) | (z & y); break;
            }
            d() = q ? r : U128(uint64_t(r));
            return true;
        }
        const bool stops = op == 1 || op == 5 || op == 9 || op == 11, compares = op == 6 || op == 7 || op == 17, moves = op == 8 || op == 10;
        if (op == 22) { if (size == 0 || size == 3) return false; }
        else if (scalar) { if (!stops && (size != 3 || !(compares || moves || op == 16))) return false; }
        else if (size == 3 && (!q || !(stops || compares || moves || op == 16 || op == 23))) return false;
        if ((op == 19 && u && size) || (op == 23 && u)) return false;
        const bool pairs = op == 20 || op == 21 || op == 23, is_unsigned = u && op != 22;
        return each(count, lane, [&](int i) -> uint64_t {
            const auto of_pair = [&](int k) { return k < count ? get(x, lane, k) : get(y, lane, k - count); };
            const uint64_t first = pairs ? of_pair(2 * i) : get(x, lane, i), second = pairs ? of_pair(2 * i + 1) : get(y, lane, i);
            const I128 p = number(first, lane, is_unsigned), r = number(second, lane, is_unsigned);
            const int by = int8_t(second);
            switch (op) {
                case 0: return uint64_t((p + r) >> 1);
                case 1: return saturated(p + r, lane, u);
                case 2: return uint64_t((p + r + 1) >> 1);
                case 4: return uint64_t((p - r) >> 1);
                case 5: return saturated(p - r, lane, u);
                case 6: return ones(p > r);
                case 7: return ones(p >= r);
                case 8: case 10: return by >= 0 ? (by > 63 ? 0 : first << by) : uint64_t(shifted(p, by, op == 10));
                case 9: case 11: return saturated(shifted(p, by, op == 11), lane, u);
                case 12: case 20: return uint64_t(std::max(p, r));
                case 13: case 21: return uint64_t(std::min(p, r));
                case 14: return uint64_t(size_of(p - r));
                case 15: return get(z, lane, i) + uint64_t(size_of(p - r));
                case 16: return u ? first - second : first + second;
                case 17: return ones(u ? first == second : (first & second) != 0);
                case 18: return u ? get(z, lane, i) - first * second : get(z, lane, i) + first * second;
                case 19: return u ? uint64_t(polynomial(first, second)) : first * second;
                case 22: return saturated((2 * p * r + (u ? I128(1) << (lane - 1) : 0)) >> lane, lane, false);
                default: return first + second;
            }
        });
    }

    // ---- three registers, one or two of them with lanes of twice the size
    bool three_different() {
        const uint32_t op = bits(15, 12);
        const bool doubles = op == 9 || op == 11 || op == 13;
        if (doubles) { if (u || size == 0 || size == 3) return false; }
        else if (scalar || op == 15) return false;
        else if (op == 14) { if (u || (size != 0 && size != 3)) return false; }
        else if (size == 3) return false;
        const U128 x = n(), y = m(), z = d();
        const int half = 64 / lane, lanes = scalar ? 1 : half, from = q && !scalar ? half : 0, twice = 2 * lane;
        if (op == 14 && size == 3) { d() = polynomial(get(x, 64, from), get(y, 64, from)); return true; }
        if (op == 4 || op == 6) return narrow(lane, [&](int i) {
            const uint64_t p = get(x, twice, i), r = get(y, twice, i);
            return ((op == 4 ? p + r : p - r) + (u ? uint64_t(1) << (lane - 1) : 0)) >> lane;
        });
        return each(lanes, twice, [&](int i) -> uint64_t {
            const I128 p = number(get(x, lane, from + i), lane, u), r = number(get(y, lane, from + i), lane, u);
            const uint64_t old = get(z, twice, i);
            switch (op) {
                case 0: return uint64_t(p + r);
                case 1: return get(x, twice, i) + uint64_t(r);
                case 2: return uint64_t(p - r);
                case 3: return get(x, twice, i) - uint64_t(r);
                case 5: return old + uint64_t(size_of(p - r));
                case 7: return uint64_t(size_of(p - r));
                case 8: return old + uint64_t(p * r);
                case 10: return old - uint64_t(p * r);
                case 12: return uint64_t(p * r);
                case 14: return uint64_t(polynomial(get(x, lane, from + i), get(y, lane, from + i)));
                default: return doubled(op == 13 ? 0 : op == 9 ? 1 : -1, old, p, r, twice);
            }
        });
    }
    uint64_t doubled(int into, uint64_t old, I128 p, I128 r, int twice) {     // sqdmull, sqdmlal, sqdmlsl: the product stops first, and then the sum
        const uint64_t product = saturated(2 * p * r, twice, false) & mask(twice);
        return into ? saturated(number(old, twice, false) + into * number(product, twice, false), twice, false) : product;
    }

    // ---- two registers
    bool two_registers() {
        const uint32_t op = bits(16, 12);
        if (op >= 12 && op != 18 && op != 19 && op != 20) return numbers_two(op);
        const U128 x = n(), z = d();
        const bool full = size == 3 && !q, only_vector = op == 0 || op == 1 || op == 2 || op == 4 || op == 5 || op == 6 || op == 19 || (op == 18 && !u);
        if (scalar && (only_vector || (op >= 8 && op <= 11 && size != 3))) return false;
        if (!scalar && full && op < 12) return false;
        const auto turned = [&](int container) { const int k = container / lane - 1; return each(count, lane, [&](int i) { return get(x, lane, i ^ k); }); };
        const auto signed_lane = [&](int i) { return number(get(x, lane, i), lane, false); };
        const int part = q && !scalar ? 64 / lane : 0;
        switch (op) {
            case 0: return size < (u ? 2 : 3) && turned(u ? 32 : 64);
            case 1: return !u && size == 0 && turned(16);
            case 2: case 6:
                if (size == 3) return false;
                return each(count / 2, 2 * lane, [&](int i) {
                    return uint64_t(number(get(x, lane, 2 * i), lane, u) + number(get(x, lane, 2 * i + 1), lane, u)) + (op == 6 ? get(z, 2 * lane, i) : 0); });
            case 3: return each(count, lane, [&](int i) { return saturated(number(get(z, lane, i), lane, u) + number(get(x, lane, i), lane, !u), lane, u); });
            case 4:
                if (size == 3) return false;
                return each(count, lane, [&](int i) {
                    const uint64_t v = get(x, lane, i);
                    int same = 0;                                            // leading zeros, or bits behind the sign that are like it
                    if (u) while (same < lane && !(v >> (lane - 1 - same) & 1)) ++same;
                    else while (same < lane - 1 && (v >> (lane - 2 - same) & 1) == v >> (lane - 1)) ++same;
                    return uint64_t(same);
                });
            case 5:
                if (size > (u ? 1 : 0)) return false;
                if (u && size == 0) { d() = q ? ~x : U128(uint64_t(~x)); return true; }
                return each(q ? 16 : 8, 8, [&](int i) {
                    uint64_t set = 0, back = 0;
                    for (int bit = 0; bit < 8; ++bit) if (get(x, 8, i) >> bit & 1) ++set, back |= 0x80u >> bit;
                    return u ? back : set;
                });
            case 7: return each(count, lane, [&](int i) { return saturated(u ? -signed_lane(i) : size_of(signed_lane(i)), lane, false); });
            case 8: return each(count, lane, [&](int i) { return ones(u ? signed_lane(i) >= 0 : signed_lane(i) > 0); });
            case 9: return each(count, lane, [&](int i) { return ones(u ? signed_lane(i) <= 0 : signed_lane(i) == 0); });
            case 10: return !u && each(count, lane, [&](int i) { return ones(signed_lane(i) < 0); });
            case 11: return each(count, lane, [&](int i) { return uint64_t(u ? -signed_lane(i) : size_of(signed_lane(i))); });
            case 18:
                if (size == 3) return false;
                return narrow(lane, [&](int i) { const uint64_t v = get(x, 2 * lane, i); return u ? saturated(number(v, 2 * lane, false), lane, true) : v; });
            case 19:
                if (!u || size == 3) return false;
                return each(64 / lane, 2 * lane, [&](int i) { return get(x, lane, part + i) << lane; });
            case 20:
                if (size == 3) return false;
                return narrow(lane, [&](int i) { return saturated(number(get(x, 2 * lane, i), 2 * lane, u), lane, u); });
            default: return false;
        }
    }
    bool across() {
        const uint32_t op = bits(16, 12);
        const U128 x = n();
        if (op == 12 || op == 13 || op == 15) {
            if (!u || (op == 13 && (a || !scalar)) || (!scalar && (!q || wide))) return false;
            return with_number(wide, [&]<class W>(W) {
                const auto one = [&](int i) { return W(get(x, int(sizeof(W)) * 8, i)); };
                const auto two = [&](W p, W r) { return op == 13 ? both(p, r, exact::add<W>) : op == 12 ? a ? both(p, r, exact::minnm<W>) : both(p, r, exact::maxnm<W>) : a ? both(p, r, exact::min<W>) : both(p, r, exact::max<W>); };
                d() = scalar ? two(one(0), one(1)) : two(two(one(0), one(1)), two(one(2), one(3)));
                return true;
            });
        }
        if (scalar) {
            if (op != 27 || u || size != 3) return false;
            d() = U128(uint64_t(x) + uint64_t(x >> 64));
            return true;
        }
        if (size == 3 || (size == 2 && !q) || (op == 27 && u) || (op != 3 && op != 10 && op != 26 && op != 27)) return false;
        I128 r = number(get(x, lane, 0), lane, u);
        for (int i = 1; i < count; ++i) {
            const I128 v = number(get(x, lane, i), lane, u);
            r = op == 10 ? std::max(r, v) : op == 26 ? std::min(r, v) : r + v;
        }
        d() = uint64_t(r) & mask(op == 3 ? 2 * lane : lane);
        return true;
    }

    // ---- by a number of places
    bool shift() {
        const uint32_t op = bits(15, 11), field = bits(22, 16);
        int log = 3;
        while (!(field >> (log + 3) & 1)) --log;
        const int width = 8 << log, lanes = scalar ? 1 : (q ? 128 : 64) / width, left = int(field) - width, right = 2 * width - int(field);
        const U128 x = n(), z = d();
        if (op == 28 || op == 31) {
            if (log < 2 || (log == 3 && !scalar && !q)) return false;
            return with_number(log == 3, [&]<class W>(W) {
                return each(lanes, width, [&](int i) {
                    uint32_t raised = 0;
                    const uint64_t v = get(x, width, i), r = op == 28 ? uint64_t(exact::from_integer<W>(v, uint32_t(right), uint32_t(width), u, s.fpcr, raised))
                                                                     : exact::to_integer<W>(W(v), uint32_t(right), uint32_t(width), u, exact::TowardsZero, s.fpcr, raised);
                    s.fpsr |= raised;
                    return r;
                });
            });
        }
        if (op >= 16 && op <= 20) {                                          // other sizes
            if (log == 3) return false;
            if (op == 20) {
                if (scalar) return false;
                const int part = q ? 64 / width : 0;
                return each(64 / width, 2 * width, [&](int i) { return uint64_t(number(get(x, width, part + i), width, u)) << left; });
            }
            if (scalar && op < 18 && !u) return false;
            const bool stops = op >= 18 || u, from_unsigned = op >= 18 && u;
            return narrow(width, [&](int i) {
                const I128 v = shifted(number(get(x, 2 * width, i), 2 * width, from_unsigned), -right, op & 1);
                return stops ? saturated(v, width, u) : uint64_t(v);
            });
        }
        const bool stops = op == 12 || op == 14;
        if (scalar ? !stops && log != 3 : log == 3 && !q) return false;
        if ((op & 1) || op > 14 || ((op == 8 || op == 12) && !u)) return false;
        return each(lanes, width, [&](int i) -> uint64_t {
            const uint64_t v = get(x, width, i), old = get(z, width, i);
            const I128 value = number(v, width, u && op != 12);
            const auto down = [&](bool rounded) { return uint64_t(shifted(value, -right, rounded)); };
            switch (op) {
                case 0: return down(false);
                case 2: return old + down(false);
                case 4: return down(true);
                case 6: return old + down(true);
                case 8: return right == 64 ? old : (old & ~(mask(width) >> right)) | v >> right;
                case 10: return u ? (old & ~(~uint64_t(0) << left)) | v << left : v << left;
                default: return saturated(shifted(value, left, false), width, u);
            }
        });
    }
    bool immediate() {
        const uint32_t mode = bits(15, 12);
        const uint64_t eight = bits(18, 16) << 5 | bits(9, 5);
        if (bits(11, 11) || (mode == 15 && u && !q)) return false;
        uint64_t v = 0;
        const auto twice = [](uint64_t word) { return word << 32 | word; };
        switch (mode >> 1) {
            case 0: v = twice(eight); break;
            case 1: v = twice(eight << 8); break;
            case 2: v = twice(eight << 16); break;
            case 3: v = twice(eight << 24); break;
            case 4: v = twice(eight << 16 | eight); break;
            case 5: v = twice(eight << 24 | eight << 8); break;
            case 6: v = mode & 1 ? twice(eight << 16 | 0xFFFF) : twice(eight << 8 | 0xFF); break;
            default:
                if (mode == 14) for (int k = 0; k < 8; ++k) v |= (u ? (eight >> k & 1 ? uint64_t(0xFF) : 0) : eight) << (8 * k);
                else {
                    const uint64_t sign = eight >> 7, b = eight >> 6 & 1, low = eight & 63;
                    v = u ? sign << 63 | (b ^ 1) << 62 | (b ? uint64_t(0xFF) << 54 : 0) | low << 48 : twice(sign << 31 | (b ^ 1) << 30 | (b ? uint64_t(0x1F) << 25 : 0) | low << 19);
                }
        }
        const bool into = mode < 12 && (mode & 1);
        U128 r = U128(v) << 64 | v;
        if (into) r = u ? d() & ~r : d() | r;
        else if (u && mode < 14) r = ~r;
        d() = q ? r : U128(uint64_t(r));
        return true;
    }

    // ---- by one lane of a register
    bool by_element() {
        const uint32_t op = bits(15, 12), high = bits(11, 11), low = bits(21, 21), last = bits(20, 20);
        const U128 x = n(), z = d();
        if (op == 9 || (!u && (op == 1 || op == 5))) {
            if (!a || (wide && low) || (wide && !scalar && !q)) return false;
            const U128 y = s.v[place(bits(20, 16))];
            const int width = wide ? 64 : 32, index = int(wide ? high : high << 1 | low);
            return with_number(wide, [&]<class W>(W) {
                const W by = W(get(y, width, index));
                return each(scalar ? 1 : (q ? 128 : 64) / width, width, [&](int i) {
                    const W p = W(get(x, width, i));
                    if (op == 9) return u ? both(p, by, exact::mulx<W>) : both(p, by, exact::mul<W>);
                    return into(W(get(z, width, i)), op == 5 ? exact::negated(p) : p, by);
                });
            });
        }
        const bool saturating = !u && (op == 3 || op == 7 || op == 11 || op == 12 || op == 13), same = op == 0 || op == 4 || op == 8, twice = op == 2 || op == 6 || op == 10;
        if (!saturating && (scalar || !(twice || (same && (op == 8) != u)))) return false;
        if (size != 1 && size != 2) return false;
        const U128 y = s.v[place(size == 1 ? bits(19, 16) : bits(20, 16))];
        const int index = int(size == 1 ? high << 2 | low << 1 | last : high << 1 | low);
        const I128 by = number(get(y, lane, index), lane, u);
        if (twice || op == 3 || op == 7 || op == 11) {
            const int part = q && !scalar ? 64 / lane : 0;
            return each(scalar ? 1 : 64 / lane, 2 * lane, [&](int i) {
                const I128 p = number(get(x, lane, part + i), lane, u);
                const uint64_t old = get(z, 2 * lane, i);
                if (saturating) return doubled(op == 11 ? 0 : op == 3 ? 1 : -1, old, p, by, 2 * lane);
                return op == 10 ? uint64_t(p * by) : op == 2 ? old + uint64_t(p * by) : old - uint64_t(p * by);
            });
        }
        return each(count, lane, [&](int i) {
            const I128 p = number(get(x, lane, i), lane, u);
            const uint64_t old = get(z, lane, i);
            if (saturating) return saturated((2 * p * by + (op == 13 ? I128(1) << (lane - 1) : 0)) >> lane, lane, false);
            return op == 8 ? uint64_t(p * by) : op == 0 ? old + uint64_t(p * by) : old - uint64_t(p * by);
        });
    }

    // ---- floating point
    template <class F> static bool with_number(bool twice, const F& f) { return twice ? f(uint64_t(0)) : f(uint32_t(0)); }
    template <class W> W both(std::type_identity_t<W> p, std::type_identity_t<W> r, W (*f)(W, W, uint64_t, uint32_t&)) {
        uint32_t raised = 0;
        const W result = f(p, r, s.fpcr, raised);
        s.fpsr |= raised;
        return result;
    }
    template <class W> W alone(std::type_identity_t<W> p, W (*f)(W, uint64_t, uint32_t&)) {
        uint32_t raised = 0;
        const W result = f(p, s.fpcr, raised);
        s.fpsr |= raised;
        return result;
    }
    template <class W> W into(W old, W p, W r) {                              // old + p * r
        uint32_t raised = 0;
        const W result = exact::fused(old, p, r, s.fpcr, raised);
        s.fpsr |= raised;
        return result;
    }
    template <class W> W compared(exact::Relation relation, bool sizes, W p, W r) {
        uint32_t raised = 0;
        const bool holds = exact::holds(relation, sizes, p, r, s.fpcr, raised);
        s.fpsr |= raised;
        return W(ones(holds));
    }
    bool numbers_three(uint32_t op) {
        if (wide && !scalar && !q) return false;
        const uint32_t which = uint32_t(u) << 4 | uint32_t(a) << 3 | op;
        const bool compares = which == 0x04 || which == 0x14 || which == 0x15 || which == 0x1C || which == 0x1D;
        const bool only_here = compares || which == 0x03 || which == 0x07 || which == 0x0F || which == 0x1A;
        if (scalar && !only_here) return false;
        const bool pairs = which == 0x10 || which == 0x12 || which == 0x16 || which == 0x18 || which == 0x1E;
        if (!compares && !pairs && !only_here && which != 0x00 && which != 0x01 && which != 0x02 && which != 0x06 && which != 0x08 && which != 0x09 && which != 0x0A && which != 0x0E && which != 0x13 && which != 0x17) return false;
        const U128 x = n(), y = m(), z = d();
        const int width = wide ? 64 : 32, lanes = scalar ? 1 : (q ? 128 : 64) / width;
        return with_number(wide, [&]<class W>(W) {
            return each(lanes, width, [&](int i) -> W {
                const auto of_pair = [&](int k) { return W(k < lanes ? get(x, width, k) : get(y, width, k - lanes)); };
                const W p = pairs ? of_pair(2 * i) : W(get(x, width, i)), r = pairs ? of_pair(2 * i + 1) : W(get(y, width, i));
                switch (which) {
                    case 0x00: case 0x10: return both(p, r, exact::maxnm<W>);
                    case 0x08: case 0x18: return both(p, r, exact::minnm<W>);
                    case 0x01: return into(W(get(z, width, i)), p, r);
                    case 0x09: return into(W(get(z, width, i)), exact::negated(p), r);
                    case 0x02: case 0x12: return both(p, r, exact::add<W>);
                    case 0x0A: return both(p, r, exact::sub<W>);
                    case 0x03: return both(p, r, exact::mulx<W>);
                    case 0x13: return both(p, r, exact::mul<W>);
                    case 0x17: return both(p, r, exact::div<W>);
                    case 0x1A: return both(p, r, exact::abd<W>);
                    case 0x06: case 0x16: return both(p, r, exact::max<W>);
                    case 0x0E: case 0x1E: return both(p, r, exact::min<W>);
                    case 0x07: return both(p, r, exact::recps<W>);
                    case 0x0F: return both(p, r, exact::rsqrts<W>);
                    case 0x04: return compared(exact::Equal, false, p, r);
                    case 0x14: return compared(exact::GreaterOrEqual, false, p, r);
                    case 0x15: return compared(exact::GreaterOrEqual, true, p, r);
                    case 0x1C: return compared(exact::Greater, false, p, r);
                    default: return compared(exact::Greater, true, p, r);
                }
            });
        });
    }
    bool numbers_two(uint32_t op) {
        const U128 x = n();
        const int part = q && !scalar ? 1 : 0;
        if (op == 22 || op == 23) {                                          // between the sizes
            if (a || (op == 23 && (u || scalar)) || (op == 22 && (u ? !wide : scalar))) return false;
            const auto changed = [&]<class To, class From>(To, From v) {
                uint32_t raised = 0;
                const To r = exact::convert<To>(v, s.fpcr, raised);
                s.fpsr |= raised;
                return uint64_t(r);
            };
            if (op == 23) return wide ? each(2, 64, [&](int i) { return changed(uint64_t(0), uint32_t(get(x, 32, 2 * part + i))); })
                                      : each(4, 32, [&](int i) { return changed(uint32_t(0), uint16_t(get(x, 16, 4 * part + i))); });
            if (!u) return wide ? narrow(32, [&](int i) { return changed(uint32_t(0), get(x, 64, i)); }) : narrow(16, [&](int i) { return changed(uint16_t(0), uint32_t(get(x, 32, i))); });
            return narrow(32, [&](int i) {
                uint32_t raised = 0;
                const uint32_t r = exact::convert_to_odd(get(x, 64, i), s.fpcr, raised);
                s.fpsr |= raised;
                return uint64_t(r);
            });
        }
        if (wide && !scalar && !q) return false;
        const int width = wide ? 64 : 32, lanes = scalar ? 1 : (q ? 128 : 64) / width;
        if (op == 28 && a) {
            if (scalar || wide) return false;
            return each(lanes, 32, [&](int i) { const uint32_t v = uint32_t(get(x, 32, i)); return uint64_t(u ? exact::ursqrte(v) : exact::urecpe(v)); });
        }
        const exact::Rounding by_mode = exact::rounding_of(s.fpcr);
        exact::Rounding mode = exact::Nearest;
        bool whole = false, to = false, flagged = false;
        switch (op) {
            case 12: case 13: if (!a) return false; break;
            case 14: if (!a || u) return false; break;
            case 15: if (!a || scalar) return false; break;
            case 24: if (scalar || (a && u)) return false; whole = true; mode = a ? exact::Up : u ? exact::Away : exact::Nearest; break;
            case 25: if (scalar) return false; whole = true; mode = u ? by_mode : a ? exact::TowardsZero : exact::Down; flagged = u && !a; break;
            case 26: to = true; mode = a ? exact::Up : exact::Nearest; break;
            case 27: to = true; mode = a ? exact::TowardsZero : exact::Down; break;
            case 28: to = true; mode = exact::Away; break;
            case 29: break;
            case 31: if (!a || scalar == u) return false; break;
            default: return false;
        }
        return with_number(wide, [&]<class W>(W) {
            return each(lanes, width, [&](int i) -> uint64_t {
                const W v = W(get(x, width, i));
                uint32_t raised = 0;
                uint64_t r = 0;
                if (whole) r = exact::round_integral(v, mode, flagged, s.fpcr, raised);
                else if (to) r = exact::to_integer(v, 0, uint32_t(width), u, mode, s.fpcr, raised);
                else switch (op) {
                    case 12: return compared<W>(u ? exact::GreaterOrEqual : exact::Greater, false, v, 0);
                    case 13: return u ? compared<W>(exact::GreaterOrEqual, false, 0, v) : compared<W>(exact::Equal, false, v, 0);
                    case 14: return compared<W>(exact::Greater, false, 0, v);
                    case 15: return u ? exact::negated(v) : W(v & W(~exact::Bits<W>::kSign));
                    case 29:
                        if (a) return u ? alone<W>(v, exact::rsqrte<W>) : alone<W>(v, exact::recpe<W>);
                        r = exact::from_integer<W>(v, 0, uint32_t(width), u, s.fpcr, raised); break;
                    default: return u ? alone<W>(v, exact::sqrt<W>) : alone<W>(v, exact::recpx<W>);
                }
                s.fpsr |= raised;
                return r;
            });
        });
    }

    // ---- memory
    uint64_t load(uint64_t at, int bytes) const {
        if (at + uint64_t(bytes) > sizeof s.memory) throw std::runtime_error("a load outside the memory of the test");
        uint64_t v = 0;
        for (int k = 0; k < bytes; ++k) v |= uint64_t(s.memory[at + uint64_t(k)]) << (8 * k);
        return v;
    }
    void store(uint64_t at, int bytes, uint64_t v) {
        if (at + uint64_t(bytes) > sizeof s.memory) throw std::runtime_error("a store outside the memory of the test");
        for (int k = 0; k < bytes; ++k) s.memory[at + uint64_t(k)] = uint8_t(v >> (8 * k));
    }
    void move_on(uint64_t base, uint64_t bytes) {
        if (!a) return;
        const uint32_t by = bits(20, 16);
        s.x[bits(9, 5)] = base + (by == 31 ? bytes : s.x[by]);
    }
    bool several_registers() {
        if (bits(21, 21) || (!a && bits(20, 16))) return false;
        int groups = 1, registers = 1;                                       // groups: how often a register is followed by the one after the whole list
        switch (bits(15, 12)) {
            case 0: registers = 4; break;
            case 2: groups = 4; break;
            case 4: registers = 3; break;
            case 6: groups = 3; break;
            case 7: break;
            case 8: registers = 2; break;
            case 10: groups = 2; break;
            default: return false;
        }
        const int log = int(bits(11, 10)), bytes = 1 << log, lanes = (q ? 16 : 8) / bytes;
        if (log == 3 && !q && registers != 1) return false;
        const uint64_t base = s.x[bits(9, 5)];
        uint64_t at = base;
        const bool loads = bits(22, 22);
        for (int g = 0; g < groups; ++g) for (int i = 0; i < lanes; ++i) for (int k = 0; k < registers; ++k, at += uint64_t(bytes)) {
            U128& v = s.v[place((bits(4, 0) + uint32_t(g + k)) & 31)];
            if (!loads) store(at, bytes, get(v, 8 * bytes, i));
            else {
                if (i == 0) v = 0;
                put(v, 8 * bytes, i, load(at, bytes));
            }
        }
        move_on(base, at - base);
        return true;
    }
    bool one_lane() {
        if (!a && bits(20, 16)) return false;
        const uint32_t op = bits(15, 13), low = bits(11, 10), upper = bits(12, 12);
        const int registers = int((op & 1) << 1 | bits(21, 21)) + 1;
        const bool loads = bits(22, 22);
        int log = int(op >> 1), index = int(uint32_t(q) << 3 | upper << 2 | low);
        bool everywhere = false;
        switch (log) {
            case 0: break;
            case 1: if (low & 1) return false; index >>= 1; break;
            case 2:
                if (low & 2) return false;
                if (low & 1) { if (upper) return false; log = 3; }
                index >>= log;
                break;
            default: if (!loads || upper) return false; log = int(low); everywhere = true; break;
        }
        const int bytes = 1 << log;
        const uint64_t base = s.x[bits(9, 5)];
        for (int k = 0; k < registers; ++k) {
            U128& v = s.v[place((bits(4, 0) + uint32_t(k)) & 31)];
            const uint64_t at = base + uint64_t(k * bytes);
            if (everywhere) {
                const uint64_t one = load(at, bytes);
                v = 0;
                for (int i = 0; i < (q ? 16 : 8) / bytes; ++i) put(v, 8 * bytes, i, one);
            } else if (loads) put(v, 8 * bytes, index, load(at, bytes));
            else store(at, bytes, get(v, 8 * bytes, index));
        }
        move_on(base, uint64_t(registers * bytes));
        return true;
    }

    // ---- aes and sha
    bool crypto_two() {
        const uint32_t op = bits(16, 12);
        const U128 x = n(), z = d();
        if (scalar) {
            switch (op) {
                case 0: d() = sha::rotated(uint32_t(x), 30); return true;
                case 1: d() = sha::one_schedule_second(z, x); return true;
                case 2: d() = sha::two_schedule_first(z, x); return true;
                default: return false;
            }
        }
        switch (op) {
            case 4: d() = aes::substituted(aes::rows(z ^ x, false), false); return true;
            case 5: d() = aes::substituted(aes::rows(z ^ x, true), true); return true;
            case 6: d() = aes::columns(x, false); return true;
            case 7: d() = aes::columns(x, true); return true;
            default: return false;
        }
    }
    bool crypto_three() {
        const uint32_t op = bits(14, 12);
        const U128 x = n(), y = m(), z = d();
        switch (op) {
            case 0: case 1: case 2: d() = sha::one_rounds(op, z, uint32_t(x), y); return true;
            case 3: d() = sha::one_schedule_first(z, x, y); return true;
            case 4: d() = sha::two_rounds(z, x, y, true); return true;
            case 5: d() = sha::two_rounds(x, z, y, false); return true;
            case 6: d() = sha::two_schedule_second(z, x, y); return true;
            default: return false;
        }
    }
};

inline bool step(uint32_t word, State& s) { return Machine(word, s).run(); }

}  // namespace vector_test
