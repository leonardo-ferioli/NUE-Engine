// Nothing yet: the package nds-gfx-geometry puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "geometry.hpp"

namespace nue::legacy::nds {
std::unique_ptr<Geometry> Geometry::create() { return nullptr; }
}  // namespace nue::legacy::nds
