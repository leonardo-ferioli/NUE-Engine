// What a `ret` means, and which `br` is one: where the address in its register came from. And with it how a function behaves towards who calls it.
#pragma once
#include "a64/analyse/graph.hpp"

namespace nue::legacy::arm::tool::a64::find {

struct Returns {
    std::map<uint32_t, Way> ways;       // of every ret, and of each br that may be one; for the others nothing here speaks for a return
    bool comes_back = false;            // some way ends in a return
    bool goes = false;                  // some way ends at an address that was loaded from somewhere else than the frame: longjmp, the last step of an unwinder, a context switch
    bool over_word = false;             // it reads the word behind the call, and every return is behind that word
    bool astray = false;                // it returns to some other distance from the call: nothing here follows that
    bool saves = false;                 // it stores its return address, its stack pointer and registers that it has to keep in memory that is not its frame: setjmp, getcontext, a context switch
};
Returns returns_of(const Code& code, const Graph& graph);

}  // namespace nue::legacy::arm::tool::a64::find
