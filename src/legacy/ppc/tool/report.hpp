// What the tool says at the end: how many problems of each kind, with some of each.
#pragma once
#include <string>
#include <vector>

namespace nue::legacy::ppc::tool {

// "80003100: cannot translate fmadds f1, f2, f3, f4" -> "cannot translate fmadds": without what is different in each.
std::string kind_of(const std::string& problem);
std::string report(const std::vector<std::string>& problems, size_t shown = 5);

}  // namespace nue::legacy::ppc::tool
