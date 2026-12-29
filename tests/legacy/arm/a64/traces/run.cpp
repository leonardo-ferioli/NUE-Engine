// run <traces.bin> recompiled|planted|native: every form of the file, against what VIXL recorded. `planted`: only the forms that have a function; the program has an error in
// it and has to end with 1.
#include "a64/traces/traces.hpp"
#include "nue_legacy/arm/a64/run.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

using namespace nue::legacy::arm;

extern const A64Function kFunctions[];                                                   // table.cpp, which generate.cpp wrote
extern const size_t kFunctionCount;

int main(int argc, char** argv) {
    if (argc != 3) return std::fprintf(stderr, "usage: run <traces.bin> recompiled|planted|native\n"), 2;
    const std::string how = argv[2];
    traces::Traces t;
    if (!traces::read(argv[1], t)) return 1;
    if (kFunctionCount != t.words.size()) return std::fprintf(stderr, "ERROR: the code is of other recordings\n"), 1;

    A64Code code;
    static A64Context c;
    a64_clear(c, a64_default_host(), code);
    const traces::Step recompiled = [](uint32_t word, traces::State& s) {
        std::memcpy(c.v, s.v, sizeof s.v);
        c.x[0] = s.x0;
        c.n = c.z = c.c = c.o = 0;
        kFunctions[word](c);
        std::memcpy(s.v, c.v, sizeof s.v);
        s.x0 = c.x[0];
        s.nzcv = uint32_t(c.n) << 3 | uint32_t(c.z) << 2 | uint32_t(c.c) << 1 | c.o;
    };
    const traces::Step step = how == "native" ? traces::on_this_processor(t.words) : recompiled;

    size_t forms = 0, words = 0, without = 0, bad = 0;
    traces::Tally all;
    for (const traces::Form& f : t.forms) {
        if (how != "native" && std::count(kFunctions + f.words_at, kFunctions + f.words_at + f.words, A64Function(nullptr))) { ++without; continue; }
        const traces::Tally one = traces::run(t, f, step);
        ++forms;
        words += f.words;
        all.right += one.right;
        all.wrong += one.wrong;
        if (one.wrong) ++bad, std::printf("%s: %llu of %llu results are wrong\n", f.name, static_cast<unsigned long long>(one.wrong), static_cast<unsigned long long>(one.right + one.wrong));
    }
    std::printf("%s: %zu forms, %zu words, %llu results right, %llu wrong in %zu forms\n", how.c_str(), forms, words, static_cast<unsigned long long>(all.right), static_cast<unsigned long long>(all.wrong), bad);
    std::printf("not tested: %zu forms that VIXL recorded and this file does not have (NUE_ARM_VIXL_TRACES names a folder with all), %u that came with later processors:\n%s",
                size_t(t.recorded) - t.absent - t.forms.size(), t.absent, t.reasons.c_str());
    if (how == "planted") return all.wrong ? 1 : 0;
    if (without) return std::printf("ERROR: %zu forms have no function\n", without), 1;
    return all.wrong || !all.right ? 1 : 0;
}
