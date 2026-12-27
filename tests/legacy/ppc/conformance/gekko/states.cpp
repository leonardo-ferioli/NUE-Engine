#include "conformance/gekko/states.hpp"

#include "conformance/gekko/words.hpp"
#include "float/reference.hpp"
#include "quantized/model.hpp"

namespace nue::legacy::ppc::test {
using tool::Op;

namespace {
bool works_on_status(Op op) { return op == Op::mffs || op == Op::mcrfs || op == Op::mtfsb0 || op == Op::mtfsb1 || op == Op::mtfsf || op == Op::mtfsfi; }
bool is_single_arithmetic(Op op) {
    switch (op) {
        case Op::fadds: case Op::fsubs: case Op::fmuls: case Op::fdivs: case Op::fmadds: case Op::fmsubs: case Op::fnmadds: case Op::fnmsubs: return true;
        default: return false;
    }
}
}  // namespace

uint32_t States::integer() {
    static constexpr uint32_t kEdges[] = {0, 1, 2, 31, 32, 33, 63, 64, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFF8000, 0xFFFFFFFE, 0xFFFFFFFF};
    switch (below(6)) {
        case 0: case 1: case 2: return kEdges[below(20)];
        case 3: return below(128);
        default: return next();
    }
}

uint32_t States::single() {
    static constexpr uint32_t kEdges[] = {0, 0x80000000, 0x3F800000, 0xBF800000, 0x3F000000, 0x40000000, 0x7F7FFFFF, 0x00800000, 0x80800000, 0x007FFFFF, 0x00000001,
        0x80000001, 0x7F800000, 0xFF800000, 0x7FC00000, 0xFFC12345, 0x7F812345, 0xFFA00000, 0x4B000000, 0x4F000000, 0xCF000000, 0x34000000};
    switch (below(10)) {
        case 0: case 1: return kEdges[below(22)];
        case 2: return next();
        case 3: return (next() & 0x80000000u) | (120 + below(20)) << 23 | (next() & 0x00700000u);                // few bits: sums and products are exact, or halfway
        default: return (next() & 0x80000000u) | (107 + below(40)) << 23 | (next() & 0x007FFFFFu);
    }
}
uint64_t States::single_as_double() { return widened(single()); }

uint64_t States::number() {
    static constexpr uint64_t kEdges[] = {0x41DFFFFFFFC00000ull, 0x41E0000000000000ull, 0xC1E0000000000000ull, 0xC1E0000000200000ull, 0x41DFFFFFFFE00000ull, 0x3FE0000000000000ull,
        0x3FF8000000000000ull, 0xBFE0000000000000ull, 0x4004000000000000ull, 0xC004000000000000ull, 0x3FDFFFFFFFFFFFFFull, 0x7FEFFFFFFFFFFFFFull, 0x0010000000000000ull,
        0x0000000000000001ull, 0x7FF4000000000001ull, 0xFFF8000000000123ull, 0x3FF0000010000000ull, 0x3FF0000030000000ull, 0x47EFFFFFF0000000ull, 0x380FFFFFFFFFFFFFull};
    switch (below(6)) {
        case 0: return kEdges[below(20)];
        case 1: return uint64_t(next()) << 32 | next();
        case 2: case 3: return single_as_double();
        default: return (uint64_t(next() & 0x80000000u) | (983 + below(80)) << 20 | (next() & 0xFFFFFu)) << 32 | next();
    }
}

void States::floating(const tool::Insn& i, State& s) {
    const bool paired = tool::info(i.op).ext == tool::Ext::Paired, singles = paired || (is_single_arithmetic(i.op) && !doubles_in_singles_);
    for (auto& f : s.f) {
        f[0] = singles ? single_as_double() : number();
        f[1] = single_as_double();                                      // a second half never holds anything else
    }
    if (!is_memory(i.op) && below(6) == 0) {                            // what has no result, and two NaNs: random numbers hardly ever meet like that
        static constexpr uint32_t kSpecial[] = {0, 0x80000000, 0x7F800000, 0xFF800000, 0x7FC12340, 0xFFC56780, 0x3F800000};
        for (const uint32_t n : {i.ra(), i.rb(), i.rc()}) for (uint64_t& half : s.f[n]) half = widened(kSpecial[below(7)]);
    }
    uint32_t status = 0;
    if (works_on_status(i.op)) status = next();
    else if (is_quantized(i.op)) status = 0;                            // pureikyubu computes its powers of two in the host's mode
    else status = below(4) | (i.word & 1 ? next() & 0xFFF80700u : 0);   // the exceptions show in CR1 after a form with a dot
    s.fpscr = summed_up(status & ~status_bit(kNI), false);              // pureikyubu has no NI. The tests in ../float do
}

uint32_t States::address(const tool::Insn& i, State& s) {
    uint32_t ea = kWindow + 0x80 + below(0x100);
    if (i.op == Op::lwarx || i.op == Op::stwcx_rc) ea &= ~3u;
    else if (below(2)) ea &= ~7u;
    if (has_offset(i.op)) {
        const uint32_t offset = uint32_t(is_quantized(i.op) ? i.ps_offset() : i.simm());
        if (i.ra() == 0) return offset;
        s.r[i.ra()] = ea - offset;
    } else if (has_index(i.op)) {
        static constexpr uint32_t kSmall[] = {0, 4, 1, 0xFFFFFFF8u};
        const uint32_t index = i.ra() == 0 ? ea : below(2) ? kSmall[below(4)] : next();
        s.r[i.rb()] = index;
        if (i.ra() != 0) s.r[i.ra()] = ea - index;
    } else {                                                            // lswi, stswi
        if (i.ra() == 0) return 0;
        s.r[i.ra()] = ea;
    }
    return ea;
}

uint32_t States::make(const tool::Insn& i, State& s, uint8_t (&memory)[kMemoryBytes]) {
    for (uint32_t& r : s.r) r = integer();
    floating(i, s);
    s.cr = next();
    s.xer = next() & 0xE000007Fu;
    s.lr = next() | 0x10000;                                            // nowhere near the code
    s.ctr = integer();
    s.msr = (next() & ~0x4000u) | 0x2000u;                              // floating point is on, and the program may do what a system does
    s.hid2 = 0xF0000000u;                                               // paired singles, quantised accesses and the locked cache too
    for (uint32_t& g : s.gqr) g = (next() & 0x3F073F07u);
    for (uint32_t& v : s.srr) v = next();
    for (uint32_t& v : s.sprg) v = next();
    for (uint32_t& v : s.bridge) v = next();
    s.reserved = 0;
    s.reserved_address = 0;
    s.event = kNoEvent;
    if (i.op == Op::bc || i.op == Op::bclr) s.ctr = below(3) ? below(3) : next();
    if (i.op == Op::bclr && i.link()) s.lr = kLanding | below(4);       // the last two bits do not count
    if (i.op == Op::bcctr) s.ctr = kLanding | below(4);
    if (i.op == Op::lswx || i.op == Op::stswx) s.xer = (s.xer & ~0x7Fu) | (below(8) ? below(33) : 0);       // more would load over the address
    if (!is_memory(i.op)) return 0;
    for (uint32_t at = 0; at < kWindowEnd; at += 4) {
        if (at == 64) at = kWindow;                                     // lswi and stswi without a register reach address 0
        const uint32_t w = below(2) ? next() : single();
        for (uint32_t k = 0; k < 4; ++k) memory[at + k] = uint8_t(w >> (24 - 8 * k));
    }
    const uint32_t ea = address(i, s);
    if (i.op == Op::stwcx_rc && below(3)) { s.reserved = 1; s.reserved_address = ea; }
    return ea;
}

}  // namespace nue::legacy::ppc::test
