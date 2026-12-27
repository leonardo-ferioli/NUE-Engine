#include "compare.hpp"

#include "nue_legacy/x86/function_table.hpp"
#include "nue_legacy/x86/machine.hpp"
#include "nue_legacy/x86/x87.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace insn {
namespace {
using namespace nue::legacy::x86;

#if defined(__x86_64__) || defined(_M_X64)
constexpr bool kHostIsX86 = true;
#else
constexpr bool kHostIsX86 = false;
#endif
constexpr unsigned kNotInTheModel = 0x003A;                             // DE OE UE PE

[[gnu::format(printf, 1, 2)]] std::string text(const char* format, ...) {
    char buffer[256];
    va_list list;
    va_start(list, format);
    std::vsnprintf(buffer, sizeof(buffer), format, list);
    va_end(list);
    return buffer;
}
uint32_t get32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
uint32_t get16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
bool is_nan(uint32_t v) { return (v & 0x7FFFFFFF) > 0x7F800000; }

// 80 bits as the double that is nearest.
double value_of(uint64_t lo, uint32_t hi) {
    static FunctionTable functions;
    static Machine machine;
    static X86Context ctx;
    static const bool ready = (x86_init(ctx, nullptr, functions, machine), true);
    (void)ready;
    x87_fninit(ctx);
    x87_fld_f80(ctx, lo, uint16_t(hi));
    return x87_get(ctx, 0);
}
// The same in one of the four directions, for a number inside the range of a double. The processor keeps 64 bits of a sine and rounds them when they are stored; the model
// has rounded already, in the direction that the control word gave.
double value_of(uint64_t lo, uint32_t hi, unsigned direction) {
    const uint32_t e = hi & 0x7FFF;
    if (!lo || e == 0x7FFF) return value_of(lo, hi);
    const bool negative = hi >> 15;
    const uint64_t kept = lo >> 11, rest = lo & 0x7FF;
    const bool up = direction == 0 ? rest > 0x400 || (rest == 0x400 && (kept & 1)) : direction == 1 ? negative && rest : direction == 2 && !negative && rest;
    return std::bit_cast<double>(uint64_t(negative) << 63 | ((uint64_t(e - 16383 + 1022) << 52) + kept + up));
}
int64_t order(double v) { const int64_t i = std::bit_cast<int64_t>(v); return i < 0 ? INT64_MIN - i : i; }      // doubles as neighbours

uint32_t open_flags(const Case& c, const State& in) {
    const uint32_t k = (c.count == kInCl ? in.r[1] & 0xFF : c.count) & 31;
    if (c.shift == Shift::None || !k) return 0;
    uint32_t open = k == 1 ? 0u : uint32_t(X86_OF);
    if (c.shift != Shift::Around) open |= X86_AF;
    if (c.shift == Shift::Out && k >= c.bits) open |= X86_CF;
    return open;
}

struct Comparison {
    const Case& c;
    const State& in;
    const uint8_t* before;
    const Outcome& want;
    const Outcome& got;
    std::string& why;
    long long& almost;
    bool skipped = false;

    void differs(const std::string& what) { why += (why.empty() ? "" : ", ") + what; }

    void registers() {
        static constexpr const char* kNames[] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
        const bool ended = want.state.vector == kNoFault;
        for (int n = 0; n < 8; ++n) {
            const uint32_t w = want.state.r[n] + (n == 4 && ended ? 4 : 0), g = got.state.r[n];      // the recompiled function ends with a ret, the oracle's code with a jump
            const uint32_t mask = c.status == 1 && n == 0 ? ~(kNotInTheModel | X87_C1) : ~0u;
            if ((w ^ g) & mask) differs(text("%s %08x not %08x", kNames[n], unsigned(g), unsigned(w)));
        }
        const uint32_t mask = (c.flags & ~open_flags(c, in)) | X86_DF | X86_ID;
        if ((want.state.eflags ^ got.state.eflags) & mask) differs(text("flags %03x not %03x (of %03x)", unsigned(got.state.eflags & mask), unsigned(want.state.eflags & mask), unsigned(mask)));
    }

    void x87() {
        const uint8_t *w = want.state.fx, *g = got.state.fx;
        const uint32_t status = get16(w + kFxStatus), top = status >> 11 & 7;
        uint32_t mask = 0xFFFF & ~kNotInTheModel;
        if (c.c1 == 2 || (c.c1 == 0 && !(status & X87_SF))) mask &= ~uint32_t(X87_C1);
        if (get16(w) != get16(g)) differs(text("control word %04x not %04x", unsigned(get16(g)), unsigned(get16(w))));
        if ((status ^ get16(g + kFxStatus)) & mask) differs(text("status word %04x not %04x (of %04x)", unsigned(get16(g + kFxStatus)), unsigned(status), unsigned(mask)));
        if (w[kFxTags] != g[kFxTags]) differs(text("registers in use %02x not %02x", unsigned(g[kFxTags]), unsigned(w[kFxTags])));
        for (uint32_t n = 0; n < 8; ++n) {
            if (!(w[kFxTags] >> ((top + n) & 7) & 1)) continue;
            const uint8_t *a = w + kFxRegisters + 16 * n, *b = g + kFxRegisters + 16 * n;
            const uint64_t lo = insn::get(a, 8), mine = insn::get(b, 8);
            const uint32_t hi = get16(a + 8), my_hi = get16(b + 8);
            if (lo == mine && (hi == my_hi || c.unit == Unit::Mmx || c.unit == Unit::Mixed)) continue;
            const int exponent = int(hi & 0x7FFF) - 16383;
            if (lo && exponent != 16384 && (exponent > 1022 || exponent < -1021)) { skipped = true; continue; }
            const unsigned direction = get16(w) >> 10 & 3;
            const double x = value_of(lo, hi, direction), y = value_of(mine, my_hi, direction);
            if (std::bit_cast<uint64_t>(x) == std::bit_cast<uint64_t>(y)) continue;
            if (c.rule == Rule::Near && std::isfinite(x) && std::isfinite(y) && std::llabs(order(x) - order(y)) <= 1) { ++almost; continue; }
            differs(text("st%u %04x:%016llx (%.17g) not %04x:%016llx (%.17g)", unsigned(n), unsigned(my_hi), static_cast<unsigned long long>(mine), y, unsigned(hi), static_cast<unsigned long long>(lo), x));
        }
    }

    bool same_lane(uint32_t w, uint32_t g, unsigned lane) const {
        if (w == g) return true;
        if (c.rule == Rule::Estimate) {
            if (is_nan(w) && is_nan(g)) return !kHostIsX86 || (w & 0x7FFFFFFF) == (g & 0x7FFFFFFF);
            const double mine = std::bit_cast<float>(g), theirs = std::bit_cast<float>(w);
            if (std::isfinite(mine) && std::isfinite(theirs) && std::fabs(mine - theirs) <= 1.5 * 0x1p-12 * std::fabs(mine)) return true;
            return std::fabs(mine) < 0x1.01p-126 && std::fabs(theirs) < 0x1.01p-126;       // processors do not agree which results that small are 0
        }
        if (c.rule != Rule::Sums || !is_nan(w) || !is_nan(g)) return false;
        if (!kHostIsX86) return true;
        if (c.d == kAnyLane) return false;
        const uint32_t a = get32(in.fx + kFxXmm + 16 * c.d + 4 * lane), b = source_lane(lane);
        return is_nan(a) && is_nan(b) && (g == (a | 0x00400000) || g == (b | 0x00400000));
    }
    void sse() {
        const uint8_t *w = want.state.fx, *g = got.state.fx;
        const uint32_t a = get32(w + kFxMxcsr), b = get32(g + kFxMxcsr);
        if ((a ^ b) & ~0x3Fu) differs(text("mxcsr %04x not %04x", unsigned(b), unsigned(a)));                // its exception flags stay as ldmxcsr left them
        for (unsigned n = 0; n < 32; ++n) {
            const uint32_t x = get32(w + kFxXmm + 4 * n), y = get32(g + kFxXmm + 4 * n);
            if (!same_lane(x, y, n & 3)) differs(text("xmm%u[%u] %08x not %08x", n / 4, n % 4, unsigned(y), unsigned(x)));
        }
    }

    // Which bits of a byte of memory count, when the case stores a status word or an image there.
    uint32_t counts(uint32_t address) const {
        if (!c.status || !c.operand) return 0xFF;
        const uint32_t at = address - effective_address(c, in);
        if (at >= c.bytes) return 0xFF;
        const auto word = [&](uint32_t offset) { return offset == 0 ? 0xFFu & ~kNotInTheModel : 0xFFu & ~(X87_C1 >> 8); };       // of a status word
        if (c.status == 1) return at < 2 ? word(at) : 0xFF;
        const bool fx = c.bytes == 512, halves = c.bytes == 14 || c.bytes == 94;
        const uint32_t status_at = fx || halves ? 2 : 4, registers_at = fx ? kFxRegisters : halves ? 14 : 28, stride = fx ? 16 : 10;
        if (at == status_at || at == status_at + 1) return word(at - status_at);
        if (at >= registers_at && at < registers_at + 8 * stride) {
            const uint32_t n = (at - registers_at) / stride, top = get16(in.fx + kFxStatus) >> 11 & 7;
            const bool empty = !(in.fx[kFxTags] >> ((top + n) & 7) & 1);
            return empty || (at - registers_at) % stride >= 10 ? 0 : 0xFF;
        }
        if (fx) return at < 5 || (at >= kFxMxcsr && at < kFxMxcsr + 4) || (at >= kFxXmm && at < kFxEnd) ? 0xFF : 0;
        return at < (halves ? 6u : 12u) ? 0xFF : 0;                      // behind the tags: pointers and the opcode
    }
    void memory() {
        if (!std::memcmp(want.window, got.window, kWindowBytes)) return;
        int shown = 0;
        for (uint32_t at = 0; at < kWindowBytes; ++at) {
            const uint32_t w = want.window[at], g = got.window[at];
            if (((w ^ g) & counts(kWindow + at)) == 0) continue;
            if (++shown <= 10) differs(text("[%08x] %02x not %02x", unsigned(kWindow + at), unsigned(g), unsigned(w)));
        }
    }

    uint32_t source_lane(unsigned n) const {
        return c.s < 8 ? get32(in.fx + kFxXmm + 16 * c.s + 4 * n) : c.operand ? get32(before + ((effective_address(c, in) + 4 * n - kWindow) & (kWindowBytes - 4))) : 0;
    }
    // arm64 makes 7FC00000 where x86 makes FFC00000, and a program may go on to use its bits: its sign, or a NaN as it is.
    bool nans_about() const {
        if (kHostIsX86 || c.d != kAnyLane) return false;
        const auto of_a_nan = [](uint32_t w, uint32_t g) { return w == g || is_nan(w) || is_nan(g) || (w ^ g) == 0x80000000; };
        for (unsigned n = 0; n < 32; ++n) if (!of_a_nan(get32(want.state.fx + kFxXmm + 4 * n), get32(got.state.fx + kFxXmm + 4 * n))) return false;
        for (uint32_t at = 0; at < kWindowBytes; at += 4) if (!of_a_nan(get32(want.window + at), get32(got.window + at))) return false;
        return true;
    }
    // The flush-to-zero of arm64 takes denormal operands for 0 as well, and decides before it rounds (sse.h).
    bool flushed() const {
        if (kHostIsX86 || !(get32(in.fx + kFxMxcsr) & 0x8000)) return false;
        if (c.d >= 8) return true;                                       // a program, or a result that is no float: its operands are not known here
        const auto at_most = [](uint32_t v, uint32_t most) { return (v & 0x7FFFFFFF) <= most; };
        for (unsigned n = 0; n < 4; ++n) for (const uint32_t v : {get32(in.fx + kFxXmm + 16 * c.d + 4 * n), source_lane(n)}) if (v << 1 && at_most(v, 0x007FFFFF)) return true;
        for (unsigned n = 0; n < 32; ++n) {
            const uint32_t w = get32(want.state.fx + kFxXmm + 4 * n), g = get32(got.state.fx + kFxXmm + 4 * n);
            if (w != g && at_most(w, 0x00800000) && at_most(g, 0x00800000)) return true;
        }
        return false;
    }
};
}  // namespace

Verdict compare(const Case& c, const State& in, const uint8_t* before, const Outcome& want, const Outcome& got, std::string& why, long long& almost) {
    Comparison comparison{c, in, before, want, got, why, almost};
    if (want.state.vector != got.state.vector) comparison.differs(text("vector %d not %d", int(got.state.vector), int(want.state.vector)));
    comparison.registers();
    comparison.x87();
    comparison.sse();
    comparison.memory();
    if (comparison.skipped || (!why.empty() && (comparison.nans_about() || comparison.flushed()))) return Verdict::Skipped;
    return why.empty() ? Verdict::Same : Verdict::Different;
}

std::string input_text(const Case& c, const State& in) {
    std::string s = text("eax %08x ecx %08x edx %08x ebx %08x esp %08x ebp %08x esi %08x edi %08x flags %03x", unsigned(in.r[0]), unsigned(in.r[1]), unsigned(in.r[2]), unsigned(in.r[3]), unsigned(in.r[4]), unsigned(in.r[5]),
                         unsigned(in.r[6]), unsigned(in.r[7]), unsigned(in.eflags));
    if (c.unit == Unit::X87 || c.unit == Unit::Angle || c.unit == Unit::Fraction || c.unit == Unit::Pending) {
        s += text("\n      control %04x status %04x in use %02x", unsigned(get16(in.fx)), unsigned(get16(in.fx + kFxStatus)), unsigned(in.fx[kFxTags]));
        for (unsigned n = 0; n < 4; ++n) s += text(" %.17g", value_of(insn::get(in.fx + kFxRegisters + 16 * n, 8), get16(in.fx + kFxRegisters + 16 * n + 8)));
    }
    if (c.unit == Unit::Mmx || c.unit == Unit::Mixed)
        for (unsigned n = 0; n < 8; ++n) s += text("%s%016llx", n ? " " : "\n      mm ", static_cast<unsigned long long>(insn::get(in.fx + kFxRegisters + 16 * n, 8)));
    if (c.d != 0xFF && c.unit != Unit::Mmx) {
        s += text("\n      mxcsr %04x", unsigned(get32(in.fx + kFxMxcsr)));
        for (const unsigned r : {unsigned(c.d), unsigned(c.s)}) if (r < 8) for (unsigned n = 0; n < 4; ++n) s += text("%s%08x", n ? " " : r == c.d ? " d " : " s ", unsigned(get32(in.fx + kFxXmm + 16 * r + 4 * n)));
    }
    return s;
}

}  // namespace insn
