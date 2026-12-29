// VIXL's recordings: what an ARM processor gave for each form of an instruction, on lists of inputs. make_traces.py turns the headers into one file, this reads it and
// repeats what VIXL's test-simulator-aarch64.cc did with each form. Whoever runs an instruction, a recompiled function or the word on a processor, is `Step`.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace traces {

using U128 = unsigned __int128;

// The operands stand in the same registers in every form: v1, v2 and v3, the result in v0 or x0. A comparison answers in the flags.
struct State {
    U128 v[4];
    uint64_t x0;
    uint32_t nzcv;
};
using Step = std::function<void(uint32_t word, State&)>;                                 // by the place of the word in Traces::words

enum class Kind : uint32_t {
    Scalar,         // every input, pair or triple of inputs, each alone in its register
    Flags,          // the same, of a comparison
    Integer,        // the same, to a general register; the words are the numbers of bits behind the point
    Slide,          // the inputs go through v1 like through a pipe, a lane further each time. v0 starts at zero, or as a copy of v1, and the words follow each other on it
    SlideTwo,       // both lists do, the second one once for each lane of the first. v0 starts with the first 16 bytes of the list d, and the words follow each other on it
    Insert,         // as Slide, with v0 from the list d for every word
};
constexpr uint32_t kNoList = ~0u;

struct List { uint32_t at, size, count; };                                               // bytes of an element
struct Form {
    char name[32];
    Kind kind;
    uint32_t operands;                                                                   // of Scalar and Flags
    uint32_t d, n, m;                                                                    // lists
    uint32_t start_n, start_m;                                                           // where in its list the first contents of the register lie
    uint32_t window;                                                                     // bytes of v1 that the inputs go through
    uint32_t copy;                                                                       // v0 starts as v1
    uint32_t words_at, words;
    uint32_t results_at, each, width, steps;                                             // bytes of a result, and of one of its lanes; how often all words run
};
static_assert(sizeof(List) == 12 && sizeof(Form) == 92);

struct Traces {
    std::vector<List> lists;
    std::vector<Form> forms;
    std::vector<uint32_t> words;
    std::vector<uint8_t> data;
    uint32_t recorded = 0, absent = 0;                                                   // forms that VIXL has, and how many of them a Cortex-A57 has not
    std::string reasons;                                                                 // of the absent ones, a line each
};
bool read(const std::string& path, Traces& out);

struct Tally { uint64_t right = 0, wrong = 0; };
// Runs one form and says on the console what is wrong, the first few times.
Tally run(const Traces& t, const Form& form, const Step& step);

// native.cpp: the words on the processor of this machine; exit code 77 where that cannot be.
Step on_this_processor(const std::vector<uint32_t>& words);

}  // namespace traces
