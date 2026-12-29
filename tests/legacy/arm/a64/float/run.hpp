// The guest of these tests, and what its functions are asked.
#pragma once
#include "a64/float/inputs.hpp"
#include "a64/float/known.hpp"
#include "a64/float/words.hpp"
#include "nue_test.h"

#include <filesystem>
#include <string>

namespace float_test {

struct Called { uint32_t address; std::vector<uint32_t> words; };           // from the start of the image
inline std::vector<Called> functions(bool of_sequences) {
    std::vector<Called> out;
    uint32_t at = of_sequences ? kSequences : kFirst;
    if (of_sequences) for (const std::vector<uint32_t>& words : sequences<Random>()) { out.push_back({at, words}); at += uint32_t(words.size() * 4 + 4); }
    else for (const uint32_t word : words()) { out.push_back({at, {word}}); at += 8; }
    return out;
}
inline constexpr uint64_t kJunk = uint64_t(0x99999999) << 32;                                               // above a single, which does not say what is there
// What a function is asked, and in which modes. A sequence is asked what its first words would be.
inline std::vector<Question> questions(const Called& f) {
    const uint32_t word = f.words[0], size = word >> 22 & 3;
    if (f.words.size() == 1) {
        std::vector<Question> out = size == 3 ? halves() : size == 0 ? questions<uint32_t>(word) : questions<uint64_t>(word);
        for (Question& q : out) {
            if ((word & 0xFF000000) != 0x1F000000) q.v[2] = q.v[0];                                       // v2 and v3 are the operands of some
            if ((word & 0x7C00) == 0x4000) q.v[1] = q.v[0];
            if (size == 0) for (uint64_t& v : q.v) v |= kJunk;
        }
        return out;
    }
    Random r(word * 0xD1342543DE82EF95ull + f.address);
    const std::vector<uint32_t> s = edges<uint32_t>(true);
    const std::vector<uint64_t> d = edges<uint64_t>(true);
    std::vector<Question> out;
    for (int k = 0; k < 400; ++k) {                                         // singles and doubles, edges and numbers near each other
        const bool twice = k & 1;
        Question q;
        const uint64_t like = 1 + r.below(twice ? 2046 : 254);
        for (uint64_t& v : q.v) {
            const bool edge = r.below(3) == 0;
            v = twice ? edge ? d[r.below(uint32_t(d.size()))] : near_number<uint64_t>(r, like) : edge ? s[r.below(uint32_t(s.size()))] : near_number<uint32_t>(r, like);
            if (!twice) v |= kJunk;
        }
        q.x = r.below(3) ? r() >> r.below(64) : r.below(4);
        q.nzcv = r() & 15;
        out.push_back(q);
    }
    return out;
}
inline bool with_halves(const Called& f) {
    for (const uint32_t word : f.words) if ((word & 0xFF000000) == 0x1E000000 && ((word >> 22 & 3) == 3 || (word >> 15 & 63) == 7)) return true;
    return false;
}
// The registers a question begins with. What lies above 64 bits is never 0: an instruction has to clear it, or to leave it alone.
inline State start(const Question& q, uint64_t fpcr) {
    State s{};
    const uint64_t above[4] = {0x1111111122222222, 0x3333333344444444, 0x5555555566666666, 0x7777777788888888}, low[4] = {q.v[0], q.v[0], q.v[1], q.v[2]};
    for (int k = 0; k < 4; ++k) s.v[k] = static_cast<unsigned __int128>(above[k]) << 64 | low[k];
    s.x[0] = q.x * 5 + 1;
    s.x[1] = q.x;                                                           // where the words have their integer
    s.nzcv = q.nzcv;
    s.fpcr = fpcr;
    return s;
}

// The registers and flags of one of the answers in known.hpp.
inline State start(const Known& k) { return start(Question{{k.n | ((k.word >> 22 & 3) == 0 ? kJunk : 0), k.m, k.a}, k.n, 9}, k.fpcr); }

struct Tally { uint32_t functions = 0, wrong = 0; uint64_t questions = 0; };
// Asks every function in every mode. `answer(function, state)` leaves in the state what the code under test makes of it; the flags of FPSR count when `status` says so.
template <class Mode, class Answer> Tally hold_against_model(bool of_sequences, bool status, const Mode& mode, const Answer& answer) {
    Tally t;
    for (const Called& f : functions(of_sequences)) {
        const std::vector<Question> asked = questions(f);
        uint32_t shown = 0;
        for (const uint64_t fpcr : modes(with_halves(f))) {
            mode(fpcr);
            for (const Question& q : asked) {
                const State before = start(q, fpcr);
                State wanted = before, got = before;
                for (const uint32_t word : f.words) step(word, wanted);
                answer(f, got);
                ++t.questions;
                if (!status) wanted.fpsr = got.fpsr = 0;
                if (wanted == got || ++shown > 3 || t.wrong > 20) continue;
                mode(0);
                std::printf("%05x:", f.address);
                for (const uint32_t word : f.words) std::printf(" %08x", word);
                std::printf("\n  asked %s\n  to be %s\n  is    %s\n", text(before).c_str(), text(wanted).c_str(), text(got).c_str());
                mode(fpcr);
            }
        }
        mode(0);
        ++t.functions;
        t.wrong += shown != 0;
    }
    std::printf("%u functions, %u wrong; %llu questions\n", t.functions, t.wrong, static_cast<unsigned long long>(t.questions));
    return t;
}

bool on_this_processor(bool of_sequences);                                  // native.cpp
void hand_written(const std::filesystem::path& folder);                     // hand.cpp
void long_loop(const std::filesystem::path& folder, const std::string& name);

}  // namespace float_test
