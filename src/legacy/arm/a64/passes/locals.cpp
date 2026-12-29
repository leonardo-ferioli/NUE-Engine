// The words of 64-bit code for guest registers in local variables: what each macro of nue_legacy/arm/a64/code.h and each function that is given the context does to the
// registers. How the pass works: tool/locals/README.md.
//
// A new word of the emitter that takes `c` belongs in this list too. Until it is there, functions with it stay in the context, and the tool says so in a note.
#include "a64/passes/passes.hpp"
#include "tool/locals/locals.hpp"

#include <charconv>
#include <unordered_map>
#include <unordered_set>

namespace nue::legacy::arm::tool {
namespace locals {
namespace {
// x0 to x31 by their number (31: sp), v0 to v31 behind them, and the four flags as one: they are written together, and comparisons read them together.
enum : uint32_t { kLink = 30, kStack = 31, kVectors = 32, kFlags = 64, kCount };

Set range(uint32_t from, uint32_t to) { Set s; for (uint32_t k = from; k <= to; ++k) s.set(k); return s; }

// Functions of numbers and lanes that are given `c`: they calculate in the mode that fpcr says, read the limits beside it, and write fpsr. Without `a64_`.
const std::unordered_set<std::string_view>& numbers() {
    static const std::unordered_set<std::string_view> names = [] {
        std::unordered_set<std::string_view> all = {
            // one number, in float.h and simd/number.h
            "fadd_s", "fadd_d", "fsub_s", "fsub_d", "fmul_s", "fmul_d", "fnmul_s", "fnmul_d", "fdiv_s", "fdiv_d", "fmax_s", "fmax_d", "fmin_s", "fmin_d", "fmaxnm_s", "fmaxnm_d", "fminnm_s", "fminnm_d",
            "fcmp_s", "fcmp_d", "fcmpe_s", "fcmpe_d", "fsqrt_s", "fsqrt_d", "fmadd_s", "fmadd_d", "fmsub_s", "fmsub_d", "fnmadd_s", "fnmadd_d", "fnmsub_s", "fnmsub_d", "frint_s", "frint_d",
            "fmulx_s", "fmulx_d", "fabd_s", "fabd_d", "frecps_s", "frecps_d", "frsqrts_s", "frsqrts_d", "frecpe_s", "frecpe_d", "frsqrte_s", "frsqrte_d", "frecpx_s", "frecpx_d",
            "fcvts_s", "fcvts_d", "fcvtu_s", "fcvtu_d", "scvtf_s", "scvtf_d", "ucvtf_s", "ucvtf_d", "fcvt_d_s", "fcvt_s_d", "fcvt_h_s", "fcvt_h_d", "fcvt_s_h", "fcvt_d_h", "fcvtx_s_d",
            // lanes, in simd/
            "fadd", "fsub", "fmul", "fdiv", "fmulx", "fabd", "fmax", "fmin", "fmaxnm", "fminnm", "frecps", "frsqrts", "frecpe", "frsqrte", "fmla", "fmls", "fsqrt", "frint", "fcvts", "fcvtu", "scvtf", "ucvtf",
            "faddp", "fmaxp", "fminp", "fmaxnmp", "fminnmp", "fmaxv", "fminv", "fmaxnmv", "fminnmv", "fcmeq", "fcmge", "fcmgt", "facge", "facgt", "fcvtl_s_h", "fcvtl_d_s", "fcvtn_h_s", "fcvtn_s_d",
            "fcvtxn_s_d", "qadd", "qsub", "qadd_other", "qabs", "qneg", "qshl", "qshlu", "qshlv", "qrshlv", "qshift", "qdmulh", "qrdmulh", "qdmull", "qdmlal", "qdmlsl", "qxtn", "qxtun", "qshrn", "qrshrn",
            "qshrun", "qrshrun", "fit", "unknown"};
        return all;
    }();
    return names;
}

class A64 final : public Machine {
public:
    explicit A64(const Ways& ways) : Machine(ways) {
        const Set all = range(0, kFlags), flags = range(kFlags, kFlags), link = range(kLink, kLink);
        // The Procedure Call Standard: x19 to x29, sp and the lower halves of v8 to v15 come back as they were. The upper halves belong to nobody, so that the local's will do
        // as well as the callee's. The flags do not outlive a call or a return.
        const Set kept = ways.convention ? range(19, 29) | range(kStack, kStack) | range(kVectors + 8, kVectors + 15) : Set(), lost = ways.convention ? flags : Set();

        const auto hook = [&](std::string_view name, const Set& sees, const Set& changes) { Word w; w.sees = sees; w.changes = changes; words_[name] = w; };
        const auto leave = [&](std::string_view name, const Set& sees, bool rare) { Word w; w.sees = sees; w.leaves = true; w.rare = rare; words_[name] = w; };

        for (const std::string_view name : {"A64_CALL", "A64_CALL_INDIRECT", "A64_CALL_OVER_WORD"}) hook(name, all & ~link & ~lost, all & ~kept);         // x30 is written by the call
        for (const std::string_view name : {"A64_SVC", "A64_SPIN", "A64_READ_REGISTER", "A64_WRITE_REGISTER", "A64_TICKS"}) hook(name, all, all);
        hook("a64_set_fpcr", all, all);                                             // nobody looks, but what was calculated before and what is behind must not meet: locals.cpp
        words_["a64_load_exclusive"];                                               // the reservation, which no register is
        words_["a64_store_exclusive"];
        for (const std::string_view name : {"a64_fcmp_s", "a64_fcmp_d", "a64_fcmpe_s", "a64_fcmpe_d"}) hook(name, {}, flags);
        leave("return", all & ~lost, false);
        leave("A64_RETURN_BY", all & ~lost, false);
        for (const std::string_view name : {"A64_TAIL", "A64_JUMP", "A64_JUMP_HERE"}) leave(name, all, false);
        for (const std::string_view name : {"A64_STOP", "A64_SWITCH_MISS"}) leave(name, all, true);
        leave("throw", {}, true);                                                   // on to the frame that waits: the context is already the one of the place where it goes
        for (const std::string_view name : {"a64_adds", "a64_subs", "a64_ands", "a64_set_flags"}) words_[name].writes = flags;
        words_["a64_flags"].reads = flags;
        // Guest memory is host memory: nobody hears of an access.
        for (const std::string_view name : {"A64_LOAD8", "A64_LOAD16", "A64_LOAD32", "A64_LOAD64", "A64_LOAD128", "A64_STORE8", "A64_STORE16", "A64_STORE32", "A64_STORE64", "A64_STORE128", "A64_IMAGE",
                                            "A64_SWITCH", "A64_CTR_EL0", "A64_DCZID_EL0"}) words_[name];
    }

    std::string_view function() const override { return "A64_FUNC"; }
    uint32_t registers() const override { return kCount; }
    const Word* word(std::string_view name) const override {
        if (const auto w = words_.find(name); w != words_.end()) return &w->second;
        return rounds(name) ? &free_ : nullptr;
    }
    bool rounds(std::string_view name) const override { return name.starts_with("a64_") && numbers().count(name.substr(4)); }
    // One function for the flags in the context, another for the flags in locals.
    std::string local_word(std::string_view name) const override { return "a64_local_" + std::string(name.substr(4)); }
    std::string local_context() const override { return "n_, z_, c_, l_"; }
    std::string_view around_value(uint32_t reg) const override { return reg >= kVectors && reg < kFlags ? std::string_view("a64_local_v") : std::string_view(); }

    Place place(const Text& t, size_t at) const override {
        Place p;
        const std::string_view field = t[at + 2];
        p.tokens = 3;
        if (field == "x" || field == "v") {
            const std::string_view number = t[at + 4];
            uint32_t n = 99;
            if (t[at + 3] != "[" || t[at + 5] != "]" || std::from_chars(number.data(), number.data() + number.size(), n).ptr != number.data() + number.size() || n > 31) return p;
            p.tokens = 6;
            p.kind = Place::Register;
            p.number = field == "x" ? n : kVectors + n;
            p.local = names(p.number)[0];
            if (field == "v") { p.target = p.local; p.local = "a64_local_q(" + p.local + ")"; }
            return p;
        }
        if (field == "n" || field == "z" || field == "c" || field == "o") {
            p.kind = Place::Register;
            p.number = kFlags;
            p.written = false;
            p.local = field == "o" ? "(n_ != l_)" : std::string(field) + "_";
            // c.n == c.o is "not less", which is what the local is about.
            const std::string_view relation = t[at + 3], before = at ? t[at - 1] : std::string_view(), behind = t[at + 7];
            const auto apart = [](std::string_view s) { return s == "(" || s == ")" || s == "&&" || s == "||" || s == "?" || s == ":" || s == "," || s == ";" || s == "="; };
            if (field == "n" && (relation == "==" || relation == "!=") && t[at + 4] == "c" && t[at + 5] == "." && t[at + 6] == "o" && apart(before) && apart(behind)) {
                p.tokens = 7;
                p.local = relation == "==" ? "!l_" : "(l_ != 0)";
            }
            return p;
        }
        for (const std::string_view other : {"tpidr", "tpidrro", "fpcr", "fpsr", "exclusive_bytes"}) if (field == other) p.kind = Place::Other;
        return p;
    }

    std::string declaration(uint32_t reg, bool loaded) const override {
        const std::string name = names(reg)[0];
        if (reg == kFlags) return loaded ? "[[maybe_unused]] uint8_t n_ = c.n, z_ = c.z, c_ = c.c, l_ = c.n ^ c.o;" : "[[maybe_unused]] uint8_t n_ = 0, z_ = 0, c_ = 0, l_ = 0;";
        if (reg >= kVectors) return "[[maybe_unused]] A64Local " + name + " = " + (loaded ? "a64_local_v(" + field(reg) + ")" : std::string("{}")) + ";";
        return "[[maybe_unused]] uint64_t " + name + " = " + (loaded ? field(reg) : std::string("0")) + ";";
    }
    std::string load(uint32_t reg) const override {
        if (reg == kFlags) return "n_ = c.n; z_ = c.z; c_ = c.c; l_ = c.n ^ c.o;";
        return names(reg)[0] + " = " + (reg >= kVectors ? "a64_local_v(" + field(reg) + ")" : field(reg)) + ";";
    }
    std::string store(uint32_t reg) const override {
        if (reg == kFlags) return "c.n = n_; c.z = z_; c.c = c_; c.o = n_ ^ l_;";
        return field(reg) + " = " + (reg >= kVectors ? "a64_local_q(" + names(reg)[0] + ")" : names(reg)[0]) + ";";
    }
    std::vector<std::string> names(uint32_t reg) const override {
        if (reg == kFlags) return {"n_", "z_", "c_", "l_"};
        return {(reg < kVectors ? "x" + std::to_string(reg) : "v" + std::to_string(reg - kVectors)) + "_"};
    }

    // Nothing polls, and an access of memory is one of the host's.
    std::string guard(Word::Memory, const std::vector<std::string>&, const std::string&, const std::string& store) const override { return store; }
    std::string poll(const std::vector<std::string>&, const std::string&, const std::string&) const override { return {}; }

    Set choose(const std::vector<double>& gain) const override {
        Set s = best(gain, kVectors, 32, ways().vectors);
        if (ways().general) s |= best(gain, 0, 32, ways().general) | best(gain, kFlags, 1, 1);
        return s;
    }

private:
    static std::string field(uint32_t reg) { return (reg < kVectors ? "c.x[" + std::to_string(reg) : "c.v[" + std::to_string(reg - kVectors)) + "]"; }
    std::unordered_map<std::string_view, Word> words_;
    Word free_;
};
}  // namespace

std::unique_ptr<Machine> a64_machine(const Ways& ways) { return std::make_unique<A64>(ways); }

constinit const std::string_view a64_helpers = R"(// Registers in local variables (registers_as_locals, vectors_as_locals). The flags are n, z, c and l: less, which is n != overflow and what a compiler knows as one
// comparison. A vector register is a vector to the compiler too, where the context has a number of 128 bits.
typedef uint64_t A64Local __attribute__((vector_size(16)));
[[gnu::always_inline]] inline A64Local a64_local_v(unsigned __int128 v) { return (A64Local)v; }
[[gnu::always_inline]] inline unsigned __int128 a64_local_q(A64Local v) { return (unsigned __int128)v; }
template <class T> [[gnu::always_inline]] inline T a64_local_adds(uint8_t& n, uint8_t& z, uint8_t& c, uint8_t& l, T a, T b, uint32_t carry = 0) {
    T r;
    const bool c1 = __builtin_add_overflow(a, b, &r), c2 = __builtin_add_overflow(r, T(carry), &r);
    n = uint8_t(r >> (sizeof(T) * 8 - 1));
    z = r == 0;
    c = c1 || c2;
    l = n ^ uint8_t((~(a ^ b) & (a ^ r)) >> (sizeof(T) * 8 - 1));
    return r;
}
template <class T> [[gnu::always_inline]] inline T a64_local_subs(uint8_t& n, uint8_t& z, uint8_t& c, uint8_t& l, T a, T b) {
    const T r = a - b;
    n = uint8_t(r >> (sizeof(T) * 8 - 1));
    z = a == b;
    c = a >= b;
    if constexpr (sizeof(T) == 8) l = int64_t(a) < int64_t(b);
    else l = int32_t(a) < int32_t(b);
    return r;
}
template <class T> [[gnu::always_inline]] inline T a64_local_ands(uint8_t& n, uint8_t& z, uint8_t& c, uint8_t& l, T a, T b) {
    const T r = a & b;
    n = l = uint8_t(r >> (sizeof(T) * 8 - 1));
    z = r == 0;
    c = 0;
    return r;
}
[[gnu::always_inline]] inline void a64_local_set_flags(uint8_t& n, uint8_t& z, uint8_t& c, uint8_t& l, uint32_t nzcv) {
    n = nzcv >> 3 & 1;
    z = nzcv >> 2 & 1;
    c = nzcv >> 1 & 1;
    l = n ^ (nzcv & 1);
}
[[gnu::always_inline]] inline uint32_t a64_local_flags(uint8_t n, uint8_t z, uint8_t c, uint8_t l) { return uint32_t(n) << 3 | uint32_t(z) << 2 | uint32_t(c) << 1 | uint32_t(n ^ l); }

)";
}  // namespace locals

namespace a64 {
void registers_to_locals(const CodeFunction&, bool general, bool vectors, std::string& text) {
    locals::to_locals(*locals::a64_machine({.general = general ? 6u : 0u, .vectors = vectors ? 8u : 0u, .convention = false, .pages = false}), text);
}
}  // namespace a64

}  // namespace nue::legacy::arm::tool
