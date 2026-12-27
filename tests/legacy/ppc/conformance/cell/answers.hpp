// The known answers of the Cell's instructions, for the program that writes the guest and for the one that runs it: each is an instruction as text, what it is given and
// what it has to give. The rules and the operands are ps3recomp's (tests/legacy/ppc/third_party/ps3recomp/rules.hpp).
#pragma once
#include "third_party/ps3recomp/rules.hpp"

#include <string>
#include <vector>

namespace nue::legacy::ppc::test {

struct Answer {
    std::string text;                                                   // for the recompiler's assembler: the result goes to r3, f3 or the condition register
    uint64_t r3 = 0, r4 = 0, r5 = 0;                                    // or f4, f5 and f6 in this order, for floating point
    uint32_t ca_before = 0, cr_before = 0;
    uint64_t want = 0, mask = ~uint64_t(0);
    int ca = -1;                                                        // -1: not looked at
    uint32_t cr = 0, cr_mask = 0;
    bool floating = false;
    const char* disputed = nullptr;                                     // where the architecture says something else than ps3recomp: why, and what
    uint64_t instead = 0;
};
inline constexpr const char* kWrappedMask = "a mask that goes round (MB > ME) takes in the whole upper half, where the rotated word stands once more: MASK(MB + 32, ME + 32) of Book I, "
    "3.3.12, and what a Cell gave to Andrew Church's test. ps3recomp has zeros, or what was there";
inline constexpr const char* kNaNToSingle = "of a NaN the first 35 bits go to the result and the other 29 are 0 (Book I, appendix, Floating-Point Round to Single-Precision Model); "
    "ps3recomp keeps all of them";

inline std::vector<Answer> cell_answers() {
    namespace p = ps3recomp_rules;
    using std::to_string;
    std::vector<Answer> all;
    const auto put = [&](Answer a) -> Answer& { all.push_back(std::move(a)); return all.back(); };
    const auto field = [](Answer& a, uint32_t value, uint32_t n) { a.cr = value << (28 - 4 * n); a.cr_mask = 0xEu << (28 - 4 * n); };      // SO is not the instruction's
    const auto with_registers = [&](const p::RegisterRule& rule, const std::string& text, uint64_t a, uint64_t b) {
        for (uint32_t ca = 0; ca < (rule.carry_in ? 2u : 1u); ++ca) {
            const p::Result r = rule.of(a, b, ca);
            put({.text = text, .r4 = a, .r5 = b, .ca_before = ca, .want = r.value, .mask = r.known ? rule.mask : 0, .ca = r.ca});
        }
    };

    // ---- integers
    for (const p::RegisterRule& rule : p::kTwoRegisters) {
        const std::string text = std::string(rule.name) + " r3, r4, r5";
        for (const uint64_t a : p::kCore) for (const uint64_t b : p::kCore) with_registers(rule, text, a, b);
        uint64_t s = 0x9E3779B97F4A7C15ull;                             // and eight pairs at random: ps3recomp's come from Python, these do not
        const auto next = [&] { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; };
        for (int k = 0; k < 8; ++k) { const uint64_t a = next(), b = next(); with_registers(rule, text, a, b); }
        for (const char* recorded : p::kRecorded) {
            if (std::string(recorded) != rule.name) continue;
            for (const auto& pair : p::kRecordPairs)
                for (uint32_t ca = 0; ca < (rule.carry_in ? 2u : 1u); ++ca) {
                    const p::Result r = rule.of(pair[0], pair[1], ca);
                    field(put({.text = std::string(rule.name) + ". r3, r4, r5", .r4 = pair[0], .r5 = pair[1], .ca_before = ca, .want = r.value, .ca = r.ca}), p::cr_signed(r.value), 0);
                }
        }
    }
    for (const p::RegisterRule& rule : p::kOneRegister) for (const uint64_t a : p::kEdges) with_registers(rule, std::string(rule.name) + " r3, r4", a, 0);
    for (const uint64_t a : p::kWithImmediates) {
        for (const int v : p::kSigned) {
            const uint64_t wide = uint64_t(int64_t(v));
            const p::Result sum = p::carry(a, wide, 0), rest = p::carry(~a, wide, 1);
            put({.text = "addic r3, r4, " + to_string(v), .r4 = a, .want = sum.value, .ca = sum.ca});
            put({.text = "subfic r3, r4, " + to_string(v), .r4 = a, .want = rest.value, .ca = rest.ca});
            put({.text = "mulli r3, r4, " + to_string(v), .r4 = a, .want = a * wide});
        }
        for (const int v : p::kUnsigned) {
            const uint64_t low = uint64_t(v), high = low << 16;
            field(put({.text = "andi. r3, r4, " + to_string(v), .r4 = a, .want = a & low}), p::cr_signed(a & low), 0);
            put({.text = "ori r3, r4, " + to_string(v), .r4 = a, .want = a | low});
            put({.text = "xori r3, r4, " + to_string(v), .r4 = a, .want = a ^ low});
            put({.text = "oris r3, r4, " + to_string(v), .r4 = a, .want = a | high});
            put({.text = "xoris r3, r4, " + to_string(v), .r4 = a, .want = a ^ high});
        }
    }
    const auto two = [](const char* name, uint32_t x, uint32_t y) { return std::string(name) + " r3, r4, " + to_string(x) + ", " + to_string(y); };
    const auto three = [&](const char* name, const uint32_t (&v)[3]) { return two(name, v[0], v[1]) + ", " + to_string(v[2]); };
    // The mask as the architecture has it, from the one of ps3recomp.
    const auto whole_mask = [](const uint32_t (&v)[3]) { return p::mask32(v[1], v[2]) | (v[1] > v[2] ? ~p::M32 : 0); };
    size_t number = 0;
    for (const uint64_t a : p::kRotated) {
        for (const auto& v : p::kRlwinm) {
            const uint64_t r = p::rotl32dup(a, v[0]);
            put({.text = three("rlwinm", v), .r4 = a, .want = r & p::mask32(v[1], v[2]), .disputed = v[1] > v[2] ? kWrappedMask : nullptr, .instead = r & whole_mask(v)});
        }
        for (const auto& v : p::kRldicl) put({.text = two("rldicl", v[0], v[1]), .r4 = a, .want = p::rotl64(a, v[0]) & p::mask64(v[1], 63)});
        for (const auto& v : p::kRldicr) put({.text = two("rldicr", v[0], v[1]), .r4 = a, .want = p::rotl64(a, v[0]) & p::mask64(0, v[1])});
        for (const auto& v : p::kRldic) put({.text = two("rldic", v[0], v[1]), .r4 = a, .want = p::rotl64(a, v[0]) & p::mask64(v[1], 63 - v[0])});
        if (++number > 4) continue;
        for (const uint64_t old : {uint64_t(0), p::M64, uint64_t(0xCCCCCCCCCCCCCCCCull)})
            for (const auto& v : p::kRlwimi) {
                const uint64_t r = p::rotl32dup(a, v[0]), m = p::mask32(v[1], v[2]), w = whole_mask(v);
                put({.text = three("rlwimi", v), .r3 = old, .r4 = a, .want = (r & m) | (old & ~m), .disputed = v[1] > v[2] ? kWrappedMask : nullptr, .instead = (r & w) | (old & ~w)});
            }
        for (const uint64_t old : {uint64_t(0), uint64_t(0x5A5A5A5A5A5A5A5Aull)})
            for (const auto& v : p::kRldimi) {
                const uint64_t m = p::mask64(v[1], 63 - v[0]);
                put({.text = two("rldimi", v[0], v[1]), .r3 = old, .r4 = a, .want = (p::rotl64(a, v[0]) & m) | (old & ~m)});
            }
        for (const uint32_t n : {0u, 1u, 17u, 31u, 32u, 63u}) {
            put({.text = "rlwnm r3, r4, r5, 0, 31", .r4 = a, .r5 = n, .want = p::rotl32dup(a, n) & p::mask32(0, 31)});
            put({.text = "rlwnm r3, r4, r5, 8, 23", .r4 = a, .r5 = n, .want = p::rotl32dup(a, n) & p::mask32(8, 23)});
        }
    }
    const auto shifted = [&](const char* name, uint64_t a, uint32_t n, int width) {
        const p::Result r = p::sra(a, n, width);
        put({.text = std::string(name) + " r3, r4, " + to_string(n), .r4 = a, .want = r.value, .ca = r.ca});
    };
    std::vector<uint64_t> words(std::begin(p::kRotated), std::end(p::kRotated)), doublewords = words;
    words.insert(words.end(), {0x80000000u, 0x7FFFFFFFu});
    doublewords.push_back(p::kTop);
    for (const uint64_t a : words) for (const uint32_t n : {0u, 1u, 8u, 31u}) shifted("srawi", a, n, 32);
    for (const uint64_t a : doublewords) for (const uint32_t n : {0u, 1u, 32u, 63u}) shifted("sradi", a, n, 64);

    // ---- the condition register
    for (const auto& v : p::kCompared) {
        field(put({.text = "cmp cr5, 1, r4, r5", .r4 = v[0], .r5 = v[1]}), p::order(int64_t(v[0]), int64_t(v[1])), 5);
        field(put({.text = "cmpl cr6, 1, r4, r5", .r4 = v[0], .r5 = v[1]}), p::order(v[0], v[1]), 6);
        field(put({.text = "cmp cr1, 0, r4, r5", .r4 = v[0], .r5 = v[1]}), p::order(p::sext32(v[0]), p::sext32(v[1])), 1);
    }
    for (const p::BitRule& rule : p::kConditionBits)
        for (uint32_t k = 0; k < 4; ++k) {                              // bits 2 and 6 into bit 22
            const uint32_t x = k >> 1, y = k & 1, before = (x ? 2u : 8u) << 28 | (y ? 2u : 8u) << 24;
            put({.text = std::string(rule.name) + " 22, 2, 6", .cr_before = before, .cr = before | rule.of(x, y) << 9, .cr_mask = 0xFFFFFFFFu});
        }

    // ---- floating point
    const auto real = [&](std::string text, uint64_t want, uint64_t a, uint64_t b = 0, uint64_t c = 0, uint64_t mask = ~uint64_t(0)) -> Answer& {
        return put({.text = std::move(text), .r3 = a, .r4 = b, .r5 = c, .want = want, .mask = mask, .floating = true});
    };
    const auto d = [](double v) { return p::bits(v); };
    for (const p::FloatRule& rule : p::kFloatPairs) {
        const std::string text = std::string(rule.name) + " f3, f4, f5";
        const auto pair = [&](uint64_t a, uint64_t b) { real(text, rule.of(a, b), a, b); };
        for (const double a : p::kFinite) for (size_t k = 0; k < 8; ++k) pair(d(a), d(p::kFinite[k]));
        pair(p::kInf, d(1));
        pair(d(1), p::kInf);
        pair(p::kInf, p::kInf | p::kTop);
        pair(p::kInf, p::kInf);
        pair(p::kNaNA, d(1));
        pair(d(1), p::kNaNB);
        pair(p::kNaNA, p::kNaNB);
        pair(d(0.0), d(-0.0));
        pair(d(-0.0), d(-0.0));
    }
    constexpr double e = 0x1p-52;
    const uint64_t sums[][3] = {{d(1 + e), d(1 - e), d(-1)}, {d(2), d(3), d(1)}, {d(1e300), d(1e300), p::kInf | p::kTop}, {d(1.5), d(-2), d(0.25)}, {d(0x1p53), d(2), d(1)}, {p::kNaNA, d(1), d(1)},
        {d(0), p::kInf, d(1)}};
    for (const auto& v : sums) real("fmadd f3, f4, f5, f6", p::fp_madd(v[0], v[1], v[2]), v[0], v[1], v[2]);
    const uint64_t infinities[] = {p::kInf, p::kInf | p::kTop, p::kNaNA};
    for (const uint64_t a : {d(1.5), d(-1.5), d(0.0), d(-0.0), infinities[0], infinities[1], infinities[2]}) {
        real("fneg f3, f4", a ^ p::kTop, a);
        real("fabs f3, f4", a & ~p::kTop, a);
        real("fnabs f3, f4", a | p::kTop, a);
    }
    for (const double a : p::kToSingle) real("frsp f3, f4", p::fp_frsp(d(a)), d(a));
    real("frsp f3, f4", p::fp_frsp(p::kInf), p::kInf);
    Answer& to_single = real("frsp f3, f4", p::fp_frsp(p::kNaNA), p::kNaNA);
    to_single.disputed = kNaNToSingle;
    to_single.instead = p::kNaN;
    for (const double a : p::kToWord) real("fctiwz f3, f4", p::fp_fctiwz(d(a)), d(a), 0, 0, p::M32);
    for (const uint64_t a : infinities) real("fctiwz f3, f4", p::fp_fctiwz(a), a, 0, 0, p::M32);
    for (const uint64_t a : p::kFromDoubleword) real("fcfid f3, f4", d(double(int64_t(a))), a);
    const uint64_t compared[][2] = {{d(1), d(2)}, {d(2), d(1)}, {d(1), d(1)}, {d(0.0), d(-0.0)}, {p::kNaNA, d(1)}, {d(1), p::kNaNA}, {p::kNaNA, p::kNaNB}, {p::kInf, d(1e300)}, {p::kInf | p::kTop, p::kInf}};
    for (const auto& v : compared) {
        Answer& a = real("fcmpu cr3, f4, f5", 0, v[0], v[1], 0, 0);
        a.cr = p::fp_fcmpu(v[0], v[1]) << 16;
        a.cr_mask = 0xFu << 16;
    }
    for (const uint64_t a : {d(1), d(-1), d(0.0), d(-0.0), infinities[0], infinities[1], infinities[2]}) real("fsel f3, f4, f5, f6", p::fp_fsel(a, d(111), d(222)), a, d(111), d(222));
    return all;
}

}  // namespace nue::legacy::ppc::test
