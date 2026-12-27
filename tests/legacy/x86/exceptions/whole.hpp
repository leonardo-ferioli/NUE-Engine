// The guest with everything in it, for the program that runs it and for the test of what the analysis finds.
#pragma once
#include "handlers.hpp"
#include "scenes_cxx.hpp"
#include "scenes_jump.hpp"
#include "scenes_seh.hpp"

namespace exceptions_test {

inline void write_guest(Guest& a) {
    add_block_handler(a);
    add_state_handler(a);
    add_jumps(a);
    add_raisers(a);
    add_seh_scenes(a);
    add_cxx_scenes(a);
    add_jump_scenes(a);
    a.function("main");
    for (const std::string& s : a.scenes) a.call(s);
    a.ret();
}

}  // namespace exceptions_test
