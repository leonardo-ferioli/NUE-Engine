// Recompiled code against the model, for every word and every mode of FPCR.
#include "a64/float/run.hpp"
#include "a64/float/guest.hpp"
#include "nue_legacy/arm/a64/integer.h"

using namespace float_test;
using namespace nue::legacy::arm;

// Runs a function with the registers of a state, and leaves in the state what it made of them.
static void run(A64Context& c, A64Function code, State& s) {
    for (int k = 0; k < 4; ++k) c.v[k] = s.v[k];
    c.x[0] = s.x[0];
    c.x[1] = s.x[1];
    c.fpsr = 0;
    a64_set_flags(c, uint32_t(s.nzcv));
    code(c);
    for (int k = 0; k < 4; ++k) s.v[k] = c.v[k];
    s.x[0] = c.x[0];
    s.x[1] = c.x[1];
    s.nzcv = a64_flags(c);
    s.fpsr = c.fpsr;
}

static void recompiled(const std::filesystem::path& folder, bool of_sequences) {
    static Guest g(folder);
    A64Context& c = g.c;
    const auto mode = [&](uint64_t fpcr) { a64_set_fpcr(c, fpcr); };
    uint32_t looked_up = ~0u;
    A64Function code = nullptr;
    const Tally t = hold_against_model(of_sequences, A64_FLOAT_STATUS, mode, [&](const Called& f, State& s) {
        if (f.address != looked_up) looked_up = f.address, code = g.code.find(g.base + f.address);
        if (!code) { s.fpcr = ~uint64_t(0); return; }
        run(c, code, s);
        if (!A64_FLOAT_STATUS && c.fpsr) s.fpcr = ~uint64_t(0);                          // the usual path leaves FPSR alone
    });
    CHECK_EQ(t.wrong, 0u);
    CHECK(t.functions > 400);
    CHECK(t.questions > (of_sequences ? 2500000u : 10000000u));
}

static void known_answers(const std::filesystem::path& folder) {
    static Guest g(folder);
    const std::vector<Called> all = functions(false);
    for (const Known& k : known()) {
        A64Function code = nullptr;
        for (const Called& f : all) if (f.words[0] == k.word) code = g.code.find(g.base + f.address);
        CHECK(code);
        if (!code) { std::printf("  no function has %08x\n", k.word); continue; }
        State s = start(k);
        a64_set_fpcr(g.c, k.fpcr);
        run(g.c, code, s);
        a64_set_fpcr(g.c, 0);
        const bool right = result_of(k.word, s) == k.result && (!A64_FLOAT_STATUS || k.status == ~0u || s.fpsr == k.status);
        CHECK(right);
        if (!right) std::printf("  %08x of %llx %llx %llx, fpcr %llx: %llx, fpsr %llx, not %llx, %x\n", k.word, static_cast<unsigned long long>(k.n), static_cast<unsigned long long>(k.m), static_cast<unsigned long long>(k.a),
                                static_cast<unsigned long long>(k.fpcr), static_cast<unsigned long long>(result_of(k.word, s)), static_cast<unsigned long long>(s.fpsr), static_cast<unsigned long long>(k.result), k.status);
    }
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string name = argv[2];
    try {
        if (name == "words") recompiled(argv[1], false);
        else if (name == "sequences") recompiled(argv[1], true);
        else if (name == "known") known_answers(argv[1]);
        else if (name == "native") CHECK(on_this_processor(false) && on_this_processor(true));
        else if (name == "functions") hand_written(argv[1]);
        else long_loop(argv[1], name);
    } catch (const std::exception& e) { return std::printf("%s\n", e.what()), 1; }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
