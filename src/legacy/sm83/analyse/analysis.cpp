#include "analyse/analysis.hpp"

namespace nue::legacy::sm83::recomp {

// Not written yet.
Analysis analyse(const Config&, Problems& problems) {
    problems.add({}, "the analysis is not written yet");
    return {};
}
bool write_analysis(const std::string&, const Analysis&) { return false; }

}  // namespace nue::legacy::sm83::recomp
