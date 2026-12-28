// Exclusives, ordered accesses, and the atomics of ARMv8.1 and 8.3. The work is in nue_legacy/arm/a64/memory.h and atomic.h; here is which function and which order.
#include "a64/emit/writer.hpp"

namespace nue::legacy::arm::tool::a64 {
namespace {

constexpr const char* kType[] = {"uint8_t", "uint16_t", "uint32_t", "uint64_t"};
const char* pair_type(bool wide) { return wide ? "unsigned __int128" : "uint64_t"; }
const char* order(bool ordered) { return ordered ? "__ATOMIC_SEQ_CST" : "__ATOMIC_RELAXED"; }

std::string pair_value(const Writer& w, bool wide, uint32_t low, uint32_t high) { return fmt::format("a64_pair({}, {})", w.r(wide, low), w.r(wide, high)); }
// Two registers from the value `v` that the line before has read.
void set_pair(Writer& w, bool wide, uint32_t low, uint32_t high) {
    w.set(true, low, wide ? "uint64_t(v)" : "uint32_t(v)");
    w.set(true, high, wide ? "uint64_t(v >> 64)" : "v >> 32");
}

}  // namespace

bool emit_atomic(Writer& w, const Insn& i) {
    const uint32_t t = i.bits(4, 0), n = i.bits(9, 5), second = i.bits(14, 10), s = i.bits(20, 16), size = i.bits(31, 30);
    const bool wide = i.bits(30, 30);                                                            // of the registers of a pair
    const std::string a = w.address(n, 0).text;
    switch (i.op()) {
        // ---- exclusives
        case A64Op::LDXR: case A64Op::LDAXR: w.set(true, t, fmt::format("a64_load_exclusive<{}, {}>(c, {})", kType[size], order(i.is(A64Op::LDAXR)), a)); return true;
        case A64Op::LDXP: case A64Op::LDAXP:
            if (t == second) { w.refuse(i, "both halves of the pair go to one register"); return true; }
            w.line("const {0} v = a64_load_exclusive<{0}, {1}>(c, {2});", pair_type(wide), order(i.is(A64Op::LDAXP)), a);
            set_pair(w, wide, t, second);
            return true;
        case A64Op::STXR: case A64Op::STLXR: case A64Op::STXP: case A64Op::STLXP: {
            const bool pair = i.is(A64Op::STXP) || i.is(A64Op::STLXP);
            if (s != 31 && (s == t || s == n || (pair && s == second))) { w.refuse(i, "the register for the result is also the address or the value"); return true; }
            const char* const how = order(i.is(A64Op::STLXR) || i.is(A64Op::STLXP));
            if (pair) w.set(true, s, fmt::format("a64_store_exclusive<{}, {}>(c, {}, {})", pair_type(wide), how, a, pair_value(w, wide, t, second)));
            else w.set(true, s, fmt::format("a64_store_exclusive<{0}, {1}>(c, {2}, {0}({3}))", kType[size], how, a, w.x(t)));
            return true;
        }
        // ---- ordered accesses. ldlar and stllr order less; nobody can tell
        case A64Op::LDAR: case A64Op::LDLAR: w.set(true, t, fmt::format("a64_load_ordered<{}>({})", kType[size], a)); return true;
        case A64Op::STLR: case A64Op::STLLR: w.line("a64_store_ordered<{0}>({1}, {0}({2}));", kType[size], a, w.x(t)); return true;
        case A64Op::LDAPRB: case A64Op::LDAPRH: case A64Op::LDAPR: w.set(true, t, fmt::format("a64_load_acquire<{}>({})", kType[size], a)); return true;

        // ---- one access that reads, computes and writes
        case A64Op::LDADDB: case A64Op::LDADDH: case A64Op::LDADD: case A64Op::LDCLRB: case A64Op::LDCLRH: case A64Op::LDCLR: case A64Op::LDEORB: case A64Op::LDEORH: case A64Op::LDEOR:
        case A64Op::LDSETB: case A64Op::LDSETH: case A64Op::LDSET: case A64Op::LDSMAXB: case A64Op::LDSMAXH: case A64Op::LDSMAX: case A64Op::LDSMINB: case A64Op::LDSMINH: case A64Op::LDSMIN:
        case A64Op::LDUMAXB: case A64Op::LDUMAXH: case A64Op::LDUMAX: case A64Op::LDUMINB: case A64Op::LDUMINH: case A64Op::LDUMIN: case A64Op::SWPB: case A64Op::SWPH: case A64Op::SWP: {
            static constexpr const char* kName[] = {"fetch_add", "fetch_clear", "fetch_xor", "fetch_set", "fetch_smax", "fetch_smin", "fetch_umax", "fetch_umin", "swap"};
            w.set(true, t, fmt::format("a64_{0}<{1}, {2}>({3}, {1}({4}))", kName[i.bits(15, 12)], kType[size], order(i.bits(23, 22)), a, w.x(s)));       // without a target: stadd ...
            return true;
        }
        case A64Op::CASB: case A64Op::CASH: case A64Op::CAS:
            w.set(true, s, fmt::format("a64_compare_swap<{0}, {1}>({2}, {0}({3}), {0}({4}))", kType[size], order(i.bits(22, 22) || i.bits(15, 15)), a, w.x(s), w.x(t)));
            return true;
        case A64Op::CASP:
            w.line("const {0} v = a64_compare_swap<{0}, {1}>({2}, {3}, {4});", pair_type(wide), order(i.bits(22, 22) || i.bits(15, 15)), a, pair_value(w, wide, s, s + 1), pair_value(w, wide, t, t + 1));
            set_pair(w, wide, s, s + 1);
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
