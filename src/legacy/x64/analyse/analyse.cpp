// The stages in their order (program.h).
#include "program.h"

#include <algorithm>

namespace nue::x64recomp {

bool analyse(Program& program) {
    find_function_starts(program);
    build_functions(program);
    // What a wrong start had hidden is looked at again after it is gone. Each round drops something for good or is the last.
    for (unsigned round = 0; round < 16; ++round) {
        mark_no_return(program);
        guess_functions(program);
        mark_no_return(program);
        if (!prune(program)) break;
    }
    compute_flag_liveness(program);
    for (auto& [rva, function] : program.functions) program.problems.insert(program.problems.end(), function.problems.begin(), function.problems.end());
    std::sort(program.notes.begin(), program.notes.end());
    program.notes.erase(std::unique(program.notes.begin(), program.notes.end()), program.notes.end());
    if (program.functions.empty()) program.problem(kNone, "no function was found: give the starts in the configuration (functions)");
    return program.problems.empty() || program.config.allow_unresolved;
}

}  // namespace nue::x64recomp
