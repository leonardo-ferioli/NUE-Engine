// Nothing yet: the package switch-nvn-commands puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "api/rows.hpp"

namespace nue::legacy::nx {
std::span<const NvnRow> command_rows() { return {}; }
}  // namespace nue::legacy::nx
