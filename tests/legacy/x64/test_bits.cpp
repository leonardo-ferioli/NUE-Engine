// The helpers of x64_bits.h against models that move or look at one bit at a time. The instruction cases ask a processor (instructions/cases_bits.cpp); this
// holds on hosts that have none to ask, and covers what a case cannot: every count, bit offsets that leave the operand, and flags that nobody reads staying as
// they were.
#include "nue_test.h"
#include "nue_legacy/x64/x64_context.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <limits>

static constexpr uint32_t CF = X64_F_CF, PF = X64_F_PF, AF = X64_F_AF, ZF = X64_F_ZF, SF = X64_F_SF, OF = X64_F_OF, kStatus = CF | PF | AF | ZF | SF | OF;

template <class T> static constexpr unsigned kWidth = sizeof(T) * 8;
template <class T> static bool top(T v) { return (uint64_t(v) >> (kWidth<T> - 1) & 1) != 0; }
template <class T> static bool bit(T v, unsigned i) { return (uint64_t(v) >> i & 1) != 0; }

// The first sixteen are where things change, the others anything.
static constexpr unsigned kNumbers = 32;
static uint64_t number(unsigned i) {
    static constexpr uint64_t kEdges[] = {0, 1, 2, 3, ~0ull, 0x7F, 0x80, 0xFF, 0x4000, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0xC0000000,
                                          0x8000000000000000};
    if (i < std::size(kEdges)) return kEdges[i];
    uint64_t v = (i + 1) * 0x9E3779B97F4A7C15ull;      // splitmix64
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
    return v ^ (v >> 31);
}

// What an instruction makes: its result, and the flags as bits of RFLAGS. A flag that is `undefined` is not compared.
template <class T> struct Outcome { T value; uint32_t flags, undefined; };

// ZF, SF and PF of a result over the flags there were.
template <class T> static uint32_t with_result(uint32_t flags, T r) {
    unsigned ones = 0;
    for (unsigned i = 0; i < 8; ++i) ones += bit(r, i);
    return (flags & ~(ZF | SF | PF)) | (r == 0 ? ZF : 0) | (top(r) ? SF : 0) | (ones % 2 == 0 ? PF : 0);
}

// helper(context, live) against model(flags before): from several flags, and for all of them, none, and each one alone being read. One that nobody reads has to
// stay.
template <class T, class Helper, class Model> static bool agrees(const char* name, uint64_t a, uint64_t b, Helper helper, Model model) {
    for (const uint32_t before : {0u, kStatus, CF, kStatus & ~CF}) {
        const Outcome<T> expected = model(before);
        for (const uint32_t live : {kStatus, 0u, CF, PF, AF, ZF, SF, OF}) {
            X64Context c{};
            x64_set_flags_word(c, before);
            const T value = helper(c, live);
            const uint32_t flags = uint32_t(x64_flags_word(c)) & kStatus, wanted = (expected.flags & live) | (before & ~live);
            if (value == expected.value && ((flags ^ wanted) & ~(expected.undefined & live)) == 0) continue;
            using Number = unsigned long long;
            std::printf("  %s, %u bits, of %llx and %llx, flags %03x, read %03x: ", name, kWidth<T>, Number(a), Number(b), before, live);
            std::printf("%llx with %03x; should be %llx with %03x (undefined %03x)\n", Number(value), flags, Number(expected.value), wanted, expected.undefined);
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------- shifts and rotates
enum class Move { Shl, Shr, Sar, Rol, Ror, Rcl, Rcr };
static constexpr const char* kMoveNames[] = {"shl", "shr", "sar", "rol", "ror", "rcl", "rcr"};

template <class T> static T moved(Move m, X64Context& c, T a, uint8_t count, uint32_t live) {
    switch (m) {
    case Move::Shl: return x64_shl<T>(c, a, count, live);
    case Move::Shr: return x64_shr<T>(c, a, count, live);
    case Move::Sar: return x64_sar<T>(c, a, count, live);
    case Move::Rol: return x64_rol<T>(c, a, count, live);
    case Move::Ror: return x64_ror<T>(c, a, count, live);
    case Move::Rcl: return x64_rcl<T>(c, a, count, live);
    default: return x64_rcr<T>(c, a, count, live);
    }
}

template <class T> static Outcome<T> moved_by_ones(Move m, T a, unsigned count, uint32_t before) {
    const unsigned k = count & (kWidth<T> == 64 ? 63 : 31);
    if (k == 0) return {a, before, 0};
    const bool sign = top(a);
    bool carry = (before & CF) != 0;
    for (unsigned i = 0; i < k; ++i) {
        const bool out = m == Move::Shl || m == Move::Rol || m == Move::Rcl ? top(a) : bit(a, 0);
        const bool in = m == Move::Sar ? top(a) : m == Move::Rol || m == Move::Ror ? out : m == Move::Rcl || m == Move::Rcr ? carry : false;
        if (m == Move::Shl || m == Move::Rol || m == Move::Rcl) a = T(T(a << 1) | T(in));
        else a = T(T(a >> 1) | T(T(in) << (kWidth<T> - 1)));
        carry = out;
    }
    const uint32_t flags = (before & ~(CF | OF)) | (carry ? CF : 0) | (top(a) != sign ? OF : 0);     // after one step OF says that the sign changed
    const uint32_t undefined = k == 1 ? 0 : OF;
    if (m == Move::Shl || m == Move::Shr || m == Move::Sar) return {a, with_result(flags, a), undefined | AF};
    return {a, flags, undefined};
}

template <class T> static void shifts_of() {
    for (int m = 0; m < 7; ++m) {
        bool good = true;
        for (unsigned i = 0; i < kNumbers && good; ++i) {
            const T a = T(number(i));
            for (unsigned count = 0; count < 256 && good; ++count)
                good = agrees<T>(kMoveNames[m], a, count, [&](X64Context& c, uint32_t live) { return moved<T>(Move(m), c, a, uint8_t(count), live); },
                                 [&](uint32_t before) { return moved_by_ones<T>(Move(m), a, count, before); });
        }
        CHECK(good);
    }
}
TEST_CASE(shifts) {
    shifts_of<uint8_t>();
    shifts_of<uint16_t>();
    shifts_of<uint32_t>();
    shifts_of<uint64_t>();
}

// Of 16-bit operands with a count above 16 this is what processors do and the manual does not promise: a follows b, and CF, as AMD has it, is 0.
template <class T> static Outcome<T> double_by_ones(bool left, T a, T b, unsigned count, uint32_t before) {
    constexpr unsigned n = kWidth<T>;
    const unsigned k = count & (n == 64 ? 63 : 31);
    if (k == 0) return {a, before, 0};
    const T first = a;
    bool carry = false;
    for (unsigned i = 0; i < k; ++i) {
        const T source = i < n ? b : first;
        carry = left ? top(a) : bit(a, 0);
        if (left) a = T(T(a << 1) | T(bit(source, n - 1 - i % n)));
        else a = T(T(a >> 1) | T(T(bit(source, i % n)) << (n - 1)));
    }
    if (k > n) carry = false;
    const uint32_t flags = (before & ~(CF | OF)) | (carry ? CF : 0) | (top(a) != top(first) ? OF : 0);
    return {a, with_result(flags, a), k == 1 ? AF : AF | OF};
}
template <class T> static void double_shifts_of() {
    for (const bool left : {true, false}) {
        bool good = true;
        for (unsigned i = 0; i < kNumbers && good; ++i) {
            const T a = T(number(i)), b = T(number((i * 7 + 5) % kNumbers));
            for (unsigned count = 0; count < 256 && good; ++count) {
                const uint8_t n = uint8_t(count);
                const auto helper = [&](X64Context& c, uint32_t live) { return left ? x64_shld<T>(c, a, b, n, live) : x64_shrd<T>(c, a, b, n, live); };
                good = agrees<T>(left ? "shld" : "shrd", a, b, helper, [&](uint32_t before) { return double_by_ones<T>(left, a, b, count, before); });
            }
        }
        CHECK(good);
    }
}
TEST_CASE(double_shifts) {
    double_shifts_of<uint16_t>();
    double_shifts_of<uint32_t>();
    double_shifts_of<uint64_t>();
}

// ---------------------------------------------------------------------------------------------------- bit tests
enum class Test { Bt, Bts, Btr, Btc };
static constexpr const char* kTestNames[] = {"bt", "bts", "btr", "btc"};

template <class T> static T tested(Test t, X64Context& c, T a, T offset, uint32_t live) {
    switch (t) {
    case Test::Bt: x64_bt<T>(c, a, offset, live); return a;
    case Test::Bts: return x64_bts<T>(c, a, offset, live);
    case Test::Btr: return x64_btr<T>(c, a, offset, live);
    default: return x64_btc<T>(c, a, offset, live);
    }
}
static bool after(Test t, bool old) { return t == Test::Bt ? old : t == Test::Bts ? true : t == Test::Btr ? false : !old; }

template <class T> static void bit_tests_of() {
    constexpr unsigned n = kWidth<T>;
    for (int t = 0; t < 4; ++t) {
        bool good = true;
        for (unsigned i = 0; i < kNumbers && good; ++i) {
            const T a = T(number(i));
            for (unsigned o = 0; o < 300 && good; ++o) {                     // in a register the offset goes round
                const T offset = T(o < 256 ? o : number(o % kNumbers));
                const unsigned place = unsigned(offset % n);
                T r = 0;
                for (unsigned j = 0; j < n; ++j) if (j == place ? after(Test(t), bit(a, j)) : bit(a, j)) r = T(r | T(T(1) << j));
                good = agrees<T>(kTestNames[t], a, offset, [&](X64Context& c, uint32_t live) { return tested<T>(Test(t), c, a, offset, live); },
                                 [&](uint32_t before) { return Outcome<T>{r, (before & ~CF) | (bit(a, place) ? CF : 0), 0}; });
            }
        }
        CHECK(good);
    }
}

// Memory with the offset in a register: bit i of a string of bytes, whatever the width of the operand, before the address too. As the recompiler writes it.
template <class T> static void bit_strings_of() {
    constexpr int kBytes = 256, kMiddle = 128;
    alignas(8) uint8_t memory[kBytes], expected[kBytes];
    for (int t = 0; t < 4; ++t) {
        bool good = true;
        for (int offset = -8 * 96; offset < 8 * 96 && good; ++offset) {
            for (int i = 0; i < kBytes; ++i) memory[i] = expected[i] = uint8_t(number(unsigned(i / 8) % 16 + 16) >> (i % 8 * 8));
            const int byte = (offset + 8 * kMiddle) / 8, place = (offset + 8 * kMiddle) % 8;
            const bool old = bit(expected[byte], unsigned(place));
            if (after(Test(t), old) != old) expected[byte] = uint8_t(expected[byte] ^ (1 << place));

            const uint64_t start = reinterpret_cast<uintptr_t>(memory + kMiddle);
            const uint64_t at = x64_bit_address<T>(start, T(offset));
            good = (at - start) % sizeof(T) == 0 && at >= start - kMiddle && at + sizeof(T) <= start + kMiddle;
            if (!good) {
                std::printf("  %s, %u bits, offset %d: the operand is %lld bytes away\n", kTestNames[t], kWidth<T>, offset, (long long)(at - start));
                break;
            }
            X64Context c{};
            T value;
            std::memcpy(&value, reinterpret_cast<const void*>(uintptr_t(at)), sizeof value);
            value = tested<T>(Test(t), c, value, T(offset), CF);
            std::memcpy(reinterpret_cast<void*>(uintptr_t(at)), &value, sizeof value);
            good = (c.cf != 0) == old && std::memcmp(memory, expected, kBytes) == 0;
            if (!good) std::printf("  %s, %u bits, offset %d: another bit\n", kTestNames[t], kWidth<T>, offset);
        }
        CHECK(good);
    }
}
TEST_CASE(bit_tests) {
    bit_tests_of<uint16_t>();
    bit_tests_of<uint32_t>();
    bit_tests_of<uint64_t>();
    bit_strings_of<uint16_t>();
    bit_strings_of<uint32_t>();
    bit_strings_of<uint64_t>();
}
TEST_CASE(far_bits) {                                  // how far an offset of each width can reach
    constexpr uint64_t at = 0x5000000000;
    CHECK_EQ(x64_bit_address<uint16_t>(at, 0x7FFF), at + 4094);
    CHECK_EQ(x64_bit_address<uint16_t>(at, 0x8000), at - 4096);
    CHECK_EQ(x64_bit_address<uint32_t>(at, 0x7FFFFFFF), at + 0x0FFFFFFC);
    CHECK_EQ(x64_bit_address<uint32_t>(at, 0x80000000), at - 0x10000000);
    CHECK_EQ(x64_bit_address<uint32_t>(at, 0xFFFFFFFF), at - 4);
    CHECK_EQ(x64_bit_address<uint64_t>(at, 0x7FFFFFFFFFFFFFFF), at + 0x0FFFFFFFFFFFFFF8);
    CHECK_EQ(x64_bit_address<uint64_t>(at, 0x8000000000000000), at - 0x1000000000000000);
    CHECK_EQ(x64_bit_address<uint64_t>(at, 63), at);
    CHECK_EQ(x64_bit_address<uint64_t>(at, 64), at + 8);
}

// ---------------------------------------------------------------------------------------------------- scans and counts
template <class T> static void scans_of() {
    constexpr unsigned n = kWidth<T>;
    constexpr T kUntouched = 0x5A, kNothing = std::numeric_limits<T>::max();
    bool good[5] = {true, true, true, true, true};
    for (unsigned i = 0; i < kNumbers + n; ++i) {
        const T a = i < kNumbers ? T(number(i)) : T(T(~T(0)) << (i - kNumbers));       // and runs of ones from each bit up
        unsigned lowest = n, highest = n, ones = 0;
        for (unsigned j = 0; j < n; ++j) if (bit(a, j)) { if (lowest == n) lowest = j; highest = j; ++ones; }
        const auto found = [&](unsigned index) {
            return [&, index](uint32_t before) { return Outcome<T>{a == 0 ? kNothing : T(index), (before & ~ZF) | (a == 0 ? ZF : 0), kStatus & ~ZF}; };
        };
        const auto counted = [&](unsigned r) {
            return [&, r](uint32_t before) { return Outcome<T>{T(r), (before & ~(CF | ZF)) | (a == 0 ? CF : 0) | (r == 0 ? ZF : 0), kStatus & ~(CF | ZF)}; };
        };
        const auto scan = [&](bool (*helper)(X64Context&, T, T&, uint32_t)) {
            return [&, helper](X64Context& c, uint32_t live) {
                T index = kUntouched;
                if (helper(c, a, index, live)) return index;
                return index == kUntouched ? kNothing : T(1);
            };
        };
        const auto bsf = scan([](X64Context& c, T v, T& index, uint32_t live) { return x64_bsf<T>(c, v, index, live); });
        const auto bsr = scan([](X64Context& c, T v, T& index, uint32_t live) { return x64_bsr<T>(c, v, index, live); });
        good[0] = good[0] && agrees<T>("bsf", a, 0, bsf, found(lowest));
        good[1] = good[1] && agrees<T>("bsr", a, 0, bsr, found(highest));
        good[2] = good[2] && agrees<T>("popcnt", a, 0, [&](X64Context& c, uint32_t live) { return x64_popcnt<T>(c, a, live); },
                                       [&](uint32_t) { return Outcome<T>{T(ones), a == 0 ? ZF : 0, 0}; });
        good[3] = good[3] && agrees<T>("lzcnt", a, 0, [&](X64Context& c, uint32_t live) { return x64_lzcnt<T>(c, a, live); },
                                       counted(a == 0 ? n : n - 1 - highest));
        good[4] = good[4] && agrees<T>("tzcnt", a, 0, [&](X64Context& c, uint32_t live) { return x64_tzcnt<T>(c, a, live); }, counted(lowest));
    }
    for (const bool g : good) CHECK(g);
}
TEST_CASE(scans_and_counts) {
    scans_of<uint16_t>();
    scans_of<uint32_t>();
    scans_of<uint64_t>();
}

// ---------------------------------------------------------------------------------------------------- BMI1
template <class T, class F> static T each_bit(F f) {
    T r = 0;
    for (unsigned i = 0; i < kWidth<T>; ++i) if (f(i)) r = T(r | T(T(1) << i));
    return r;
}
template <class T> static uint32_t zero_and_sign(T r) { return (r == 0 ? ZF : 0) | (top(r) ? SF : 0); }

template <class T> static void bmi1_of() {
    constexpr unsigned n = kWidth<T>;
    bool good[5] = {true, true, true, true, true};
    for (unsigned i = 0; i < kNumbers; ++i) {
        const T a = T(number(i));
        for (unsigned j = 0; j < kNumbers; ++j) {
            const T b = T(number(j)), r = each_bit<T>([&](unsigned k) { return !bit(a, k) && bit(b, k); });
            good[0] = good[0] && agrees<T>("andn", a, b, [&](X64Context& c, uint32_t live) { return x64_andn<T>(c, a, b, live); },
                                           [&](uint32_t) { return Outcome<T>{r, zero_and_sign(r), AF | PF}; });
        }
        unsigned lowest = n;                           // n: there is none
        if (a != 0) for (lowest = 0; !bit(a, lowest);) ++lowest;
        const uint32_t some = a != 0 ? CF : 0, none = a == 0 ? CF : 0;
        const T alone = each_bit<T>([&](unsigned k) { return k == lowest; }), up_to = each_bit<T>([&](unsigned k) { return k <= lowest; });
        const T without = each_bit<T>([&](unsigned k) { return k != lowest && bit(a, k); });
        good[1] = good[1] && agrees<T>("blsi", a, 0, [&](X64Context& c, uint32_t live) { return x64_blsi<T>(c, a, live); },
                                       [&](uint32_t) { return Outcome<T>{alone, some | zero_and_sign(alone), AF | PF}; });
        good[2] = good[2] && agrees<T>("blsmsk", a, 0, [&](X64Context& c, uint32_t live) { return x64_blsmsk<T>(c, a, live); },
                                       [&](uint32_t) { return Outcome<T>{up_to, none | zero_and_sign(up_to), AF | PF}; });
        good[3] = good[3] && agrees<T>("blsr", a, 0, [&](X64Context& c, uint32_t live) { return x64_blsr<T>(c, a, live); },
                                       [&](uint32_t) { return Outcome<T>{without, none | zero_and_sign(without), AF | PF}; });
        for (unsigned start = 0; start < 256 && good[4]; start += start < 66 ? 1 : 63)
            for (unsigned length = 0; length < 256 && good[4]; length += length < 66 ? 1 : 63) {
                const T control = T(start | length << 8 | uint64_t(i & 1) * 0xABCD0000u);      // the rest of it is ignored
                const T r = each_bit<T>([&](unsigned k) { return k < length && start + k < n && bit(a, start + k); });
                good[4] = agrees<T>("bextr", a, control, [&](X64Context& c, uint32_t live) { return x64_bextr<T>(c, a, control, live); },
                                    [&](uint32_t) { return Outcome<T>{r, r == 0 ? ZF : 0, AF | SF | PF}; });
            }
    }
    for (const bool g : good) CHECK(g);
}
TEST_CASE(bmi1) {
    bmi1_of<uint32_t>();
    bmi1_of<uint64_t>();
}

// ---------------------------------------------------------------------------------------------------- crc32
template <class T> static uint32_t crc_by_bits(uint32_t crc, T data) {
    for (unsigned i = 0; i < kWidth<T>; ++i) crc = (crc >> 1) ^ (((crc ^ uint32_t(uint64_t(data) >> i)) & 1) != 0 ? 0x82F63B78u : 0u);
    return crc;
}
// A message in steps of T, as programs do it: all ones at the start, inverted at the end.
template <class T> static uint32_t crc_of(const uint8_t* bytes, size_t size) {
    uint32_t crc = ~0u;
    for (; size >= sizeof(T); bytes += sizeof(T), size -= sizeof(T)) {
        T part;
        std::memcpy(&part, bytes, sizeof part);
        crc = x64_crc32<T>(crc, part);
    }
    for (; size != 0; ++bytes, --size) crc = x64_crc32<uint8_t>(crc, *bytes);
    return ~crc;
}
template <class T> static void crc_of_width() {
    bool good = true;
    for (unsigned i = 0; i < kNumbers && good; ++i)
        for (unsigned j = 0; j < kNumbers && good; ++j) {
            const uint32_t crc = uint32_t(number(j)), expected = crc_by_bits<T>(crc, T(number(i)));
            // the host's instruction, where it has one, and the table
            good = x64_crc32<T>(crc, T(number(i))) == expected && x64_crc32_table<T>(crc, T(number(i))) == expected;
        }
    CHECK(good);
    static const uint8_t kDigits[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK_EQ(crc_of<T>(kDigits, sizeof kDigits), 0xE3069283u);
    uint8_t message[32] = {};                          // the examples of RFC 3720, appendix B.4
    CHECK_EQ(crc_of<T>(message, sizeof message), 0x8A9136AAu);
    std::memset(message, 0xFF, sizeof message);
    CHECK_EQ(crc_of<T>(message, sizeof message), 0x62A8AB43u);
    for (unsigned i = 0; i < 32; ++i) message[i] = uint8_t(i);
    CHECK_EQ(crc_of<T>(message, sizeof message), 0x46DD794Eu);
}
TEST_CASE(crc32) {
    crc_of_width<uint8_t>();
    crc_of_width<uint16_t>();
    crc_of_width<uint32_t>();
    crc_of_width<uint64_t>();
}

TEST_MAIN_BEGIN
    RUN(shifts);
    RUN(double_shifts);
    RUN(bit_tests);
    RUN(far_bits);
    RUN(scans_and_counts);
    RUN(bmi1);
    RUN(crc32);
TEST_MAIN_END
