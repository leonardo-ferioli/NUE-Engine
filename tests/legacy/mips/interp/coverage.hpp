// Whether the interpreter knows the same instructions as the recompiler: every word of translator.hpp is given to both. Not what they do with it (differential.hpp), only whether they know it, and what it costs in
// guest time. And what the interpreter does with words that the recompiler's decoder refuses.
#pragma once

#include "emit/flow_cost.hpp"
#include "nue_test.h"
#include "stepper.hpp"
#include "translator.hpp"

#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

template <class Context, bool Big = false> void compare_coverage(Profile profile) {
    using Memory = Nowhere<Big>;
    Translator translator(profile);
    Stepper<Context, Memory> one(profile), other(profile);
    uint64_t state = 7;
    const auto random = [&state] { state += 0x9E3779B97F4A7C15ull; return uint32_t(mixed(state)); };

    unsigned both = 0, neither = 0, only_translated = 0, only_interpreted = 0, other_time = 0, not_the_same = 0;
    std::vector<uint32_t> refused;                                       // by the decoder, and the interpreter carries them out
    std::map<RabbitizerInstrId, unsigned> known;
    const auto look = [&](const recomp::Instruction& i) {
        const uint32_t word = i.word;
        const bool translated = translator.translates(i), interpreted = one.step(word, 0);
        if (translated) ++known[i.id];
        if (translated && interpreted) ++both;
        if (!translated && !interpreted) ++neither;
        if (translated && recomp::cycles(i) != interp::cost(profile, interp::Word{word}) && ++other_time <= 20) std::printf("  another time: %08X %s\n", unsigned(word), i.text().c_str());
        if (translated && !interpreted && ++only_translated <= 40) std::printf("  not interpreted: %08X %s\n", unsigned(word), i.text().c_str());
        if (!translated && interpreted) {
            if (!i.valid) refused.push_back(word);
            else if (++only_interpreted <= 40) std::printf("  no translation: %08X %s\n", unsigned(word), i.text().c_str());
        }
    };
    every_word(random, [&](uint32_t word) {
        const recomp::Instruction i = translator.decode(word);
        look(i);
        if (i.valid) return;
        if (const uint32_t plain = translator.plain(word); plain != word) if (const recomp::Instruction other = translator.decode(plain); other.valid) look(other);
    });
    // The decoder refuses an instruction with bits in a place where it has no field; the processors do not look there, and neither does the interpreter. So each of these words must be an instruction with such bits, and do
    // what it does without them.
    std::map<RabbitizerInstrId, unsigned> shown;
    unsigned long_codes = 0;
    for (const uint32_t word : refused) {
        const recomp::Instruction i = translator.decode(word);
        if (i.id == RABBITIZER_INSTR_ID_cpu_syscall) { ++long_codes; continue; }                       // the decoder gives its code ten bits; it has twenty, and the host gets all of them (host.hpp)
        const uint32_t plain = translator.plain(word);
        std::string text;
        if (!translator.decode(plain).valid) text = "no instruction with other bits either";
        else {
            const uint64_t seed = mixed(word) | 1;
            one.step(word, seed);
            other.step(plain, seed);
            text = differences(one.ctx, other.ctx);
            if (!same(one.pending, other.pending)) text += " it leaves something else for the next one";
            bool asked = one.host.events.size() == other.host.events.size();
            for (size_t k = 0; asked && k < one.host.events.size(); ++k) {
                auto x = one.host.events[k], y = other.host.events[k];
                if (!std::strcmp(x.what, "cop0")) { x.value &= 63; y.value &= 63; }                  // the host gets the whole word
                asked = x == y;
            }
            if (!asked) text += " the host is asked something else";
        }
        if (!text.empty() && ++not_the_same && ++shown[i.id] <= 3) std::printf("  %08X, as %08X %s: %s\n", unsigned(word), unsigned(plain), translator.decode(plain).text().c_str(), text.c_str());
    }
    std::printf("  %s: %zu instructions; words known to both %u, to neither %u; with bits that their instruction does not have %zu, of them different %u; system calls with a long code %u\n", profile_name(profile), known.size(), both, neither,
                refused.size() - long_codes, not_the_same, long_codes);
    CHECK_EQ(only_translated, 0u);
    CHECK_EQ(only_interpreted, 0u);
    CHECK_EQ(other_time, 0u);
    CHECK_EQ(not_the_same, 0u);
    CHECK(known.size() > 40);
}

}  // namespace nue::legacy::mips::test
