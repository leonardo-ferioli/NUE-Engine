// What the programs of these tests share: the guest, one thread of it, its registers as the model sees them, operands. The generated header comes first.
#pragma once
#include "guest.h"
#include "altivec/list.hpp"
#include "altivec/model_float.hpp"
#include "altivec/model_integer.hpp"
#include "altivec/model_permute.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <cstdio>
#include <string>

namespace nue::legacy::ppc::test {

inline constexpr FloatRules kRules = {
#if defined(NUE_ALTIVEC_EXACT)
    true, true, true, true,
#elif defined(NUE_ALTIVEC_FAST)
    false, false, false, false,
#else
    false, true, true, true,
#endif
#if defined(__x86_64__) || defined(_M_X64)
    true
#else
    false
#endif
};

struct VectorGuest {
    Program program;
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCContext ctx;
    alignas(64) uint8_t memory[256] = {};                               // at guest address 0
    std::vector<uint32_t> words = vector_words();

    bool open(int argc, char** argv) {
        std::string error;
        if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), false;
        ppc_add_module(table, guest_module);
        ppc_clear(ctx, table);
        return guest_module.code_hash == code_hash(program);
    }
    uint32_t at(const char* name) const {
        for (const FunctionSeed& f : program.functions) if (f.name == name) return f.address;
        std::fprintf(stderr, "the guest has no function %s\n", name);
        CHECK(false);
        return 0;
    }
    void call(uint32_t address) { ppc_call(ctx, memory, address); }
    void call(const char* name) { call(at(name)); }
    tool::Insn insn(size_t n) const { return tool::decode(words[n], vector_function(n), tool::profile(program.cpu)); }
};
inline VectorGuest& guest() { static VectorGuest g; return g; }

// A register holds its bytes from the last to the first.
inline PPCVRegister to_register(const Bytes& b) { PPCVRegister r; for (size_t k = 0; k < 16; ++k) r.u8[15 - k] = b[k]; return r; }
inline Bytes from_register(const PPCVRegister& r) { Bytes b{}; for (size_t k = 0; k < 16; ++k) b[k] = r.u8[15 - k]; return b; }

inline void put(PPCContext& c, const Vectors& s) {
    for (size_t n = 0; n < 32; ++n) c.v[n] = to_register(s.v[n]);
    PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (uint32_t n = 0; n < 8; ++n) cr[n]->set(s.cr >> (28 - 4 * n));
    c.vscr = s.vscr;
    if (ppc_read_fpscr(c) != s.fpscr) ppc_write_fpscr(c, s.fpscr, ~0u);
}
inline Vectors get(const PPCContext& c) {
    Vectors s;
    for (size_t n = 0; n < 32; ++n) s.v[n] = from_register(c.v[n]);
    const PPCCRRegister* const cr[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    for (uint32_t n = 0; n < 8; ++n) s.cr |= cr[n]->get() << (28 - 4 * n);
    s.vscr = c.vscr;
    s.fpscr = ppc_read_fpscr(c);
    return s;
}

// The model runs an instruction on `s`. False: it does not know it.
struct Freedom { Match word[4] = {}; };
inline bool model(Vectors& s, const tool::Insn& i, Freedom& freedom, const FloatRules& rules = kRules) {
    Work w;
    w.a = s.v[i.ra()];
    w.b = s.v[i.rb()];
    w.c = s.v[i.rc()];
    for (const tool::Field f : tool::info(i.op).operands) if (f != tool::Field::none && tool::info(f).kind == tool::Kind::Number) w.number = i.operand(f);
    if (!model_integer(w, i.op) && !model_permute(w, i.op) && !FloatModel(w, s.vscr, rules).run(i.op)) return false;
    s.v[i.rd()] = w.d;
    if (w.sat) s.vscr |= 1;
    if (has_record(i.op) && i.record_vector()) s.set_cr6(w.cr6);
    for (int n = 0; n < 4; ++n) freedom.word[n] = w.match[n];
    return true;
}

inline bool same_word(uint32_t expected, uint32_t found, Match match) {
    if (expected == found) return true;
    if (match == Match::AnyNaN) return nan32(found);
    if (match == Match::SmallestOrZero) return (expected ^ found) == 0x00800000u && !(expected & 0x7FFFFFFFu);
    if (match != Match::Near || nan32(found)) return false;
    const float x = single_of(expected), y = single_of(found);
    return std::fabs(double(x) - double(y)) <= 1e-6 * (1 + std::fabs(double(x)));
}
// Whether what the code left is what the model says, with the freedom it gives for the register `to` (32: none was written).
inline bool same(const Vectors& expected, const Vectors& found, uint32_t to = 32, const Freedom& freedom = {}) {
    if (expected.cr != found.cr || expected.vscr != found.vscr || expected.fpscr != found.fpscr) return false;
    for (uint32_t n = 0; n < 32; ++n) {
        if (expected.v[n] == found.v[n]) continue;
        if (n != to) return false;
        for (int k = 0; k < 4; ++k) if (!same_word(element<uint32_t>(expected.v[n], k), element<uint32_t>(found.v[n], k), freedom.word[k])) return false;
    }
    return true;
}

inline std::string shown(const Bytes& b) {
    char s[40];
    std::snprintf(s, sizeof s, "%08x %08x %08x %08x", element<uint32_t>(b, 0), element<uint32_t>(b, 1), element<uint32_t>(b, 2), element<uint32_t>(b, 3));
    return s;
}
inline void report(const tool::Insn& i, const Vectors& before, const Vectors& expected, const Vectors& found) {
    ++nue_test::failures();
    static int count;
    if (++count > 40) return;
    std::printf("  FAIL %s, vscr %05x, fpscr %x: a %s, b %s, c %s\n", text(i).c_str(), before.vscr, before.fpscr, shown(before.v[i.ra()]).c_str(), shown(before.v[i.rb()]).c_str(), shown(before.v[i.rc()]).c_str());
    for (size_t n = 0; n < 32; ++n) if (expected.v[n] != found.v[n]) std::printf("       v%d is %s, not %s\n", int(n), shown(found.v[n]).c_str(), shown(expected.v[n]).c_str());
    if (expected.cr != found.cr) std::printf("       cr is %08x, not %08x\n", found.cr, expected.cr);
    if (expected.vscr != found.vscr) std::printf("       vscr is %05x, not %05x\n", found.vscr, expected.vscr);
    if (expected.fpscr != found.fpscr) std::printf("       fpscr is %08x, not %08x\n", found.fpscr, expected.fpscr);
}

inline uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
Bytes some_vector(tool::Op op);                                         // operands.cpp: numbers at random and the edges of every element, with floats where they are wanted
void level_counts(Vectors& s, const tool::Insn& i);                     // vsl and vsr want the same count in every byte of B

void values_against_the_model();                                        // values.cpp
void every_instruction_is_told_apart();
void sums_rounded_once();
void what_a_cell_gave();                                                // known.cpp
void the_two_units();                                                   // modes.cpp

}  // namespace nue::legacy::ppc::test
