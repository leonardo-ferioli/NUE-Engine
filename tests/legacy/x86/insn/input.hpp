// The state and the memory a case begins with, from its number and the number of the run. The oracle and the test compute the same ones, so nothing here is floating
// point: doubles and 80-bit values are made as bits.
#pragma once
#include "record.hpp"

namespace insn {

// splitmix64. Where one expression asks twice, the left one is asked first: the language leaves it open, and clang, which compiles all of this, does it so everywhere.
struct Random {
    uint64_t state;
    uint64_t next() {
        uint64_t z = state += 0x9E3779B97F4A7C15ull;
        z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ z >> 27) * 0x94D049BB133111EBull;
        return z ^ z >> 31;
    }
    uint32_t word() { return uint32_t(next() >> 32); }
    uint32_t below(uint32_t n) { return uint32_t(uint64_t(word()) * n >> 32); }
    bool one_in(uint32_t n) { return below(n) == 0; }
};

// ---- numbers

inline uint32_t any_word(Random& r) {
    static constexpr uint32_t kEdges[] = {0, 1, 2, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF, 0xFFFFFF80, 0xFFFF8000, 0x00010001};
    return r.one_in(3) ? kEdges[r.below(sizeof(kEdges) / 4)] : r.word();
}

inline constexpr uint64_t kSign64 = 1ull << 63, kFraction64 = (1ull << 52) - 1;
inline uint64_t real_of(int32_t v) {                                    // an integer as a double
    if (!v) return 0;
    uint32_t m = v < 0 ? 0u - uint32_t(v) : uint32_t(v);
    int e = 31;
    while (!(m >> e & 1)) --e;
    return (v < 0 ? kSign64 : 0) | uint64_t(1023 + e) << 52 | ((uint64_t(m) << (52 - e)) & kFraction64);
}
// A double between 2^low and 2^high, of either sign: any significand, one a float has, or an edge.
inline uint64_t any_real(Random& r, int low = -30, int high = 30) {
#define BITS(v) __builtin_bit_cast(uint64_t, double(v))
    static constexpr uint64_t kEdges[] = {
        BITS(0.0), BITS(-0.0), BITS(1), BITS(-1), BITS(0.5), BITS(-0.5), BITS(1.5), BITS(2.5), BITS(-2.5), BITS(3), BITS(0.1), BITS(32767.5), BITS(-32768.5), BITS(65535.5), BITS(2147483647.5),
        BITS(2147483648.0), BITS(-2147483648.5), BITS(-2147483649.0), BITS(0x1p52), BITS(0x1.0000000000001p52), BITS(0x1p53), BITS(0x1p62), BITS(0x1p63), BITS(-0x1p63), BITS(0x1p64),
        BITS(999999999999999999.0), BITS(1e18), BITS(0x1.000001p0), BITS(0x1.000003p0), BITS(0x1.fffffep0), BITS(0x1.fffffffffffffp0)};
#undef BITS
    static constexpr uint64_t kSpecial[] = {0x7FF0000000000000, 0xFFF0000000000000, 0xFFF8000000000000, 0x7FF8000000000005, 0xFFFC000000000009};     // infinities, quiet NaNs
    const uint32_t kind = r.below(16);
    if (kind < 3) return kEdges[r.below(sizeof(kEdges) / 8)];
    if (kind == 3) return kSpecial[r.below(5)];
    if (kind == 4) return real_of(int32_t(r.below(2001)) - 1000);
    const uint64_t bits = r.next();
    const uint64_t v = (bits & kSign64) | uint64_t(1023 + low + int(r.below(uint32_t(high - low + 1)))) << 52 | (bits & kFraction64);
    return kind < 10 ? v & ~0x1FFFFFFFull : v;
}
inline uint64_t any_long(Random& r) { const uint64_t high = any_word(r); return high << 32 | any_word(r); }
inline uint32_t any_float(Random& r) {
    static constexpr uint32_t kEdges[] = {0, 0x80000000, 1, 0x80000001, 0x00400000, 0x007FFFFF, 0x807FFFFF, 0x00800000, 0x80800000, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000, 0x7FC00000, 0xFFC00000, 0x7FC12345,
                                          0xFFD55555, 0x7F800001, 0xFF812345, 0x3F800000, 0xBF800000, 0x3F000000, 0x3FC00000, 0xBFC00000, 0x40200000, 0xC0200000, 0x3F800001, 0x4EFFFFFF, 0x4F000000, 0xCF000000,
                                          0xCF000001, 0x4B000001, 0xCB7FFFFF, 0x4A800001};
    if (r.one_in(4)) return kEdges[r.below(sizeof(kEdges) / 4)];
    return (r.word() & 0x807FFFFF) | (87 + r.below(80)) << 23;          // 2^-40 to 2^39
}

inline uint32_t any_number(Random& r) {                                 // no NaN
    uint32_t v;
    do v = any_float(r); while ((v & 0x7FFFFFFF) > 0x7F800000);
    return v;
}

struct Ten { uint64_t lo; uint32_t hi; };                               // 80 bits
inline Ten ten_of(uint64_t real) {
    const uint32_t sign = uint32_t(real >> 63) << 15, e = uint32_t(real >> 52) & 0x7FF;
    uint64_t f = real & kFraction64;
    if (e == 0x7FF) return {1ull << 63 | f << 11, sign | 0x7FFF};
    if (e) return {1ull << 63 | f << 11, sign | (e - 1023 + 16383)};
    if (!f) return {0, sign};
    int up = 0;
    while (!(f >> 52 & 1)) { f <<= 1; ++up; }
    return {f << 11, sign | uint32_t(1 - 1023 + 16383 - up)};
}
inline uint32_t any_control(Random& r) { return 0x007Fu | (r.one_in(3) ? 0u : 0x200u) | r.below(4) << 10; }     // 24 or 53 bits, every direction, all masked
inline uint32_t any_mxcsr(Random& r) { return 0x1F80u | (r.one_in(2) ? 0u : r.below(4) << 13) | (r.one_in(8) ? 0x8000u : 0u); }

// ---- the floating point unit, as an image

inline void put(uint8_t* at, uint64_t v, uint32_t bytes) { for (uint32_t n = 0; n < bytes; ++n) at[n] = uint8_t(v >> 8 * n); }
inline uint64_t get(const uint8_t* at, uint32_t bytes) { uint64_t v = 0; for (uint32_t n = 0; n < bytes; ++n) v |= uint64_t(at[n]) << 8 * n; return v; }

inline void put_xmm(uint8_t* fx, Random& r, uint32_t (*any)(Random&)) { for (uint32_t n = 0; n < 32; ++n) put(fx + kFxXmm + 4 * n, any(r), 4); }
inline void put_mm(uint8_t* fx, Random& r) {
    for (uint32_t n = 0; n < 8; ++n) {
        put(fx + kFxRegisters + 16 * n, any_long(r), 8);
        put(fx + kFxRegisters + 16 * n + 8, 0xFFFF, 2);
    }
    const bool after_emms = r.one_in(4);
    fx[kFxTags] = after_emms ? 0 : 0xFF;
    if (after_emms) put(fx + kFxStatus, r.below(8) << 11, 2);
}
inline void put_x87(uint8_t* fx, Random& r, Unit unit) {
    const uint32_t top = r.below(8), depth = unit != Unit::X87 ? 3 : r.one_in(6) ? r.below(9) : 3 + r.below(3);
    uint32_t tags = 0;
    for (uint32_t n = 0; n < depth; ++n) tags |= 1u << ((top + n) & 7);
    if (unit == Unit::X87 && r.one_in(12)) tags = r.below(256);         // holes, as ffree and fincstp leave them
    put(fx + kFxControl, any_control(r), 2);
    put(fx + kFxStatus, top << 11 | (r.word() & 0x4700) | (unit == Unit::X87 && r.one_in(8) ? 0x01u : 0u), 2);     // C0 to C3 are what they are
    fx[kFxTags] = uint8_t(tags);
    for (uint32_t n = 0; n < 8; ++n) {
        const Ten v = ten_of(n == 0 && unit == Unit::Angle ? any_real(r, -20, 10) : n == 0 && unit == Unit::Fraction ? any_real(r, -40, -2) : any_real(r));
        put(fx + kFxRegisters + 16 * n, v.lo, 8);
        put(fx + kFxRegisters + 16 * n + 8, v.hi, 2);
    }
}
inline void put_unit(uint8_t* fx, Random& r, Unit unit) {
    for (uint32_t n = 0; n < 512; ++n) fx[n] = 0;
    put(fx + kFxControl, 0x027F, 2);
    put(fx + kFxMxcsr, 0x1F80, 4);
    switch (unit) {
    case Unit::Plain: break;
    case Unit::X87: case Unit::Angle: case Unit::Fraction: put_x87(fx, r, unit); break;
    case Unit::Pending: {
        put_x87(fx, r, Unit::X87);
        const uint32_t flag = r.one_in(2) ? 1 : 4;                      // an invalid operation or a division by zero; one time in two its mask is off
        const bool off = r.one_in(2);
        put(fx + kFxControl, 0x027F & ~(off ? flag : 0), 2);
        put(fx + kFxStatus, (get(fx + kFxStatus, 2) & 0x7F00) | flag | (off ? 0x8080 : 0), 2);
        break;
    }
    case Unit::Mmx: put_mm(fx, r); break;
    case Unit::Sse: put_xmm(fx, r, any_float); put(fx + kFxMxcsr, any_mxcsr(r), 4); break;
    case Unit::SseInteger: put_xmm(fx, r, any_word); break;
    case Unit::Numbers: put_xmm(fx, r, any_number); put(fx + kFxMxcsr, any_mxcsr(r), 4); break;
    case Unit::Mixed: put_mm(fx, r); put_xmm(fx, r, any_float); put(fx + kFxMxcsr, any_mxcsr(r), 4); break;
    }
}

// ---- memory

inline void fill_window(uint8_t* window) {                              // what the window holds before anything is put there
    Random r{1};
    for (uint32_t n = 0; n < kWindowBytes; n += 4) put(window + n, any_word(r), 4);
}

struct Memory {                                                         // the window by its guest addresses
    uint8_t* window;
    void write(uint32_t address, uint64_t v, uint32_t bytes) {
        if (address - kWindow <= kWindowBytes - bytes) put(window + (address - kWindow), v, bytes);
    }
    uint64_t read(uint32_t address, uint32_t bytes) const { return address - kWindow <= kWindowBytes - bytes ? get(window + (address - kWindow), bytes) : 0; }
};

inline uint32_t effective_address(const Case& c, const State& s) {
    uint32_t a = c.displacement + (c.fs ? kFs : 0);
    if (c.base < 8) a += s.r[c.base];
    if (c.index < 8) a += s.r[c.index] * c.scale;
    return a;
}

// fnstenv, fnsave and fxsave write such images; here they are to be read.
inline void put_environment(Memory& m, uint32_t at, const uint8_t* fx, uint32_t bytes) {
    const uint32_t step = bytes == 14 || bytes == 94 ? 2 : 4, abridged = fx[kFxTags];
    uint32_t tags = 0;
    for (uint32_t n = 0; n < 8; ++n) if (!(abridged >> n & 1)) tags |= 3u << 2 * n;
    for (uint32_t n = 0; n < 7; ++n) m.write(at + n * step, 0, step);
    m.write(at, get(fx + kFxControl, 2), 2);
    m.write(at + step, get(fx + kFxStatus, 2), 2);
    m.write(at + 2 * step, tags, 2);
    if (bytes < 94) return;
    for (uint32_t n = 0; n < 8; ++n) for (uint32_t k = 0; k < 10; k += 2) m.write(at + 7 * step + 10 * n + k, get(fx + kFxRegisters + 16 * n + k, 2), 2);
}
inline void put_pool(Memory& m, Random& r, bool numbers) {
    for (uint32_t n = 0; n < 32; ++n) {
        m.write(kDoubles + 8 * n, any_real(r, -20, 20), 8);
        m.write(kFloats + 4 * n, !r.one_in(8) ? (r.word() & 0x807FFFFF) | (107 + r.below(40)) << 23 : numbers ? any_number(r) : any_float(r), 4);
        m.write(kInts + 4 * n, r.one_in(2) ? any_word(r) : r.below(2001) - 1000, 4);
        m.write(kShorts + 2 * n, any_word(r), 2);
        if (n < 16) m.write(kLongs + 8 * n, any_long(r), 8);
        if (n < 16) m.write(kControls + 2 * n, any_control(r), 2);
    }
}
inline void put_strings(const Case& c, Memory& m, Random& r, State& s) {
    uint32_t &esi = s.r[6], &edi = s.r[7];
    const uint32_t element = c.element;
    const bool down = s.eflags & 0x400;
    if (c.hold[6] == Hold::Pointer && c.hold[7] == Hold::Pointer && r.one_in(2)) edi = esi + r.below(33) - 16;                      // the two overlap: rep movs copies what it has just written
    const uint32_t alike = r.below(10);                                 // elements that are equal to each other, and to the accumulator
    for (uint32_t n = 0; n < alike; ++n) {
        const uint32_t at = down ? 0u - n * element : n * element;
        const uint64_t v = r.one_in(2) ? s.r[0] : m.read(esi + at, element);
        m.write(esi + at, v, element);
        m.write(edi + at, r.one_in(12) ? v ^ 1 : v, element);
    }
}
inline void put_operand(const Case& c, Memory& m, Random& r, State& s, uint32_t at) {
    switch (c.plant) {
    case Plant::None: break;
    case Plant::Int8: m.write(at, any_word(r), 1); break;
    case Plant::Int16: m.write(at, any_word(r), 2); break;
    case Plant::Int32: m.write(at, any_word(r), 4); break;
    case Plant::Int64: m.write(at, r.one_in(4) ? uint64_t(int64_t(int32_t(any_word(r)))) : any_long(r), 8); break;
    case Plant::Float: m.write(at, any_float(r), 4); break;
    case Plant::Floats: for (uint32_t n = 0; n < c.bytes; n += 4) m.write(at + n, any_float(r), 4); break;
    case Plant::Double: {
        static constexpr uint64_t kRare[] = {0x7FF0000000000001, 0xFFF4000000000000, 1, 0x800FFFFFFFFFFFFF, 0x7FEFFFFFFFFFFFFF};    // signalling, denormal, the largest
        m.write(at, r.one_in(10) ? kRare[r.below(5)] : any_real(r), 8);
        break;
    }
    case Plant::Ten: {
        Ten v = ten_of(any_real(r));
        if (r.one_in(4)) { v.lo = r.next() | 1ull << 63; v.hi = (v.hi & 0x8000) | (16383 + 63); }     // an integer of 64 bits
        m.write(at, v.lo, 8);
        m.write(at + 8, v.hi, 2);
        break;
    }
    case Plant::Digits:
        for (uint32_t n = 0; n < 9; ++n) m.write(at + n, r.below(10) << 4 | r.below(10), 1);
        m.write(at + 9, r.one_in(2) ? 0x80 : 0, 1);
        break;
    case Plant::Accumulator: m.write(at, r.one_in(2) ? s.r[0] : any_word(r), c.element); break;
    case Plant::Pair: if (r.one_in(2)) m.write(at, uint64_t(s.r[2]) << 32 | s.r[0], 8); break;
    case Plant::Bounds: {
        const uint32_t size = c.bytes / 2u, middle = any_word(r);
        m.write(at, middle - r.below(100), size);
        m.write(at + size, middle + r.below(100), size);
        if (r.one_in(2)) m.write(at, 0x80000000u >> (32 - 8 * size), size);
        break;
    }
    case Plant::Flags: m.write(at, 0x202 | (r.word() & 0x200CD5), 4); break;                          // no TF, no AC, and no NT, which the system would trip over
    case Plant::Control: m.write(at, any_control(r) | (r.word() & 0xE0C0), 2); break;
    case Plant::Mxcsr: m.write(at, any_mxcsr(r) | (r.word() & 0x3F), 4); break;
    case Plant::Strings: put_strings(c, m, r, s); break;
    case Plant::Environment: case Plant::Save: {
        uint8_t fx[512];
        put_unit(fx, r, r.one_in(6) ? Unit::Mmx : Unit::X87);
        put_environment(m, at, fx, c.bytes);
        break;
    }
    case Plant::Image: {
        uint8_t fx[512];
        put_unit(fx, r, r.one_in(4) ? Unit::Mixed : Unit::X87);
        for (uint32_t n = 0; n < 512; n += 4) m.write(at + n, get(fx + n, 4), 4);
        break;
    }
    case Plant::Pool: put_pool(m, r, c.unit == Unit::Numbers); break;
    }
}

// ---- all of it. `window` holds fill_window() when it comes in
inline void make_input(const Case& c, uint32_t run, State& s, uint8_t* window) {
    Random r{uint64_t(c.seed) << 32 | run};
    s.eflags = 0x202 | (r.word() & 0x8D5) | (c.backwards && r.one_in(4) ? 0x400 : 0);
    s.vector = kNoFault;
    s.zero[0] = s.zero[1] = 0;
    for (uint32_t n = 0; n < 8; ++n) {
        uint32_t v = any_word(r);
        switch (c.hold[n]) {
        case Hold::Any: case Hold::Accumulator: case Hold::High: case Hold::High8: break;
        case Hold::Stack: v = kWindow + 0xC000 + 4 * r.below(0x400) + (r.one_in(8) ? r.below(4) : 0); break;
        case Hold::Pointer: v = kWindow + 0x6000 + r.below(0x2000); break;
        case Hold::Index: v = r.below(128) - 64; break;
        case Hold::Offset: v = r.below(128); break;
        case Hold::Aligned: v = 16 * (r.below(16) - 8); break;
        case Hold::Count: v = (v & ~0xFFu) | (r.one_in(8) ? r.below(256) : r.below(34)); break;
        case Hold::Count16: v = (v & ~0xFFu) | r.below(17) | (r.one_in(4) ? 0x20 : 0); break;
        case Hold::Repeat: v = r.below(9); break;
        case Hold::Turns: v = r.one_in(3) ? v : r.below(3); break;
        case Hold::Bit: v = r.below(8192) - 4096; break;
        case Hold::Loops: v = 1 + r.below(6); break;
        }
        s.r[n] = v;
    }
    for (uint32_t n = 0; n < 8; ++n) {                                  // what depends on another register
        if (c.hold[n] == Hold::Accumulator && r.one_in(2)) s.r[n] = s.r[0];
        if (c.hold[n] == Hold::High && !r.one_in(4)) s.r[n] = r.one_in(2) ? r.below(16) : 0u - (s.r[0] >> (c.bits - 1) & 1);
        if (c.hold[n] == Hold::High8 && !r.one_in(4)) s.r[n] = (s.r[n] & 0xFFFF0000) | (r.one_in(2) ? r.below(0x400) : (0u - r.below(0x400)) & 0xFFFF);
    }
    if (c.align > 1) {
        const uint32_t over = effective_address(c, s) & (c.align - 1u);
        if (c.base < 8) s.r[c.base] -= over;
    }
    put_unit(s.fx, r, c.unit);
    Memory m{window};
    if (c.plant != Plant::None) put_operand(c, m, r, s, effective_address(c, s));
}

}  // namespace insn
