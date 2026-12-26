// The stages in their order (program.h).
#include "program.h"

namespace nue::x64recomp {

bool analyse(Program& program) {
    find_function_starts(program);
    build_functions(program);
    mark_no_return(program);
    prune(program);
    for (auto& [rva, function] : program.functions) compute_flag_liveness(program, function);
    if (program.functions.empty()) program.problem(kNone, "no function was found: give the starts in the configuration (functions)");
    return program.problems.empty() || program.config.allow_unresolved;
}

}  // namespace nue::x64recomp
