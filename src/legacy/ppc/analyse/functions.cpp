// Where functions begin and end. Owner: package ppc-analysis. The order of the questions is the order of trust: what the loader and the configuration say, what the code
// leads to, what relocations point to, what looks like a pointer, and what is left.
#include "analyse/analysis.hpp"
#include "analyse/explore.hpp"
#include "tool/report.hpp"

#include <cstdio>
#include <utility>

namespace nue::legacy::ppc::tool {

std::vector<std::string> analyse(Unit& u) {
    analysis::Explorer e(u);
    analysis::find_helpers(e);
    analysis::add_known(e);
    e.run();
    analysis::add_pointers(e);
    for (bool first = true, more = true; more; first = false) {                 // a function that nothing named may make the address of another
        more = analysis::add_mentions(e, first);
        if (analysis::fill_gaps(e)) more = true;
    }
    analysis::write_functions(e);
    analysis::find_constants(e);
    return std::move(e.notes);
}

void find_functions(Unit& u) {
    const std::vector<std::string> notes = analyse(u);
    if (!notes.empty()) std::fprintf(stderr, "%s: the analysis could not follow everything:\n%s", u.program.name.c_str(), report(notes).c_str());
}

}  // namespace nue::legacy::ppc::tool
