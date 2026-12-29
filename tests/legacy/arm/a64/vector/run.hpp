// Every word of the guest in every mode of FPCR, against the model.
#pragma once
#include "a64/vector/questions.hpp"
#include "nue_test.h"

#include <filesystem>

namespace vector_test {

struct Tally { uint32_t functions = 0, wrong = 0; uint64_t questions = 0; };
// `answer(address, state)` leaves in the state what the code under test makes of it; `flags` are the bits of FPSR that it keeps. `numbers`: the words of floating point,
// or the others.
template <class Mode, class Answer> Tally hold_against_model(bool numbers_only, uint64_t flags, const Mode& mode, const Answer& answer) {
    Tally t;
    const std::vector<uint32_t>& all = words().here;
    for (size_t k = 0; k < all.size(); ++k) {
        const uint32_t word = all[k];
        if ((kind(word) != Kind::Integers) != numbers_only) continue;
        const Asked asked = questions(word);
        uint32_t shown = 0;
        for (const uint64_t fpcr : asked.modes) {
            mode(fpcr);
            for (State before : asked.states) {
                before.fpcr = fpcr;
                State wanted = before, got = before;
                step(word, wanted);
                wanted.fpsr &= flags;
                answer(kFirst + uint32_t(k) * 8, got);
                ++t.questions;
                if (wanted == got || ++shown > 2 || t.wrong > 30) continue;
                mode(0);
                std::printf("%08x\n  asked %s\n  to be %s\n  is    %s\n", word, text(before).c_str(), text(wanted).c_str(), text(got).c_str());
                mode(fpcr);
            }
        }
        mode(0);
        ++t.functions;
        if (shown) { ++t.wrong; if (t.wrong > 30) std::printf("%08x is wrong too\n", word); }
    }
    std::printf("%u functions, %u wrong; %llu questions\n", t.functions, t.wrong, static_cast<unsigned long long>(t.questions));
    return t;
}

bool on_this_processor(bool numbers_only);                                  // native.cpp
void hand_written(const std::filesystem::path& folder);                     // hand.cpp

}  // namespace vector_test
