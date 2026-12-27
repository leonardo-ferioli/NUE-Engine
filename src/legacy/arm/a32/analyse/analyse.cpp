#include "a32/analyse/find.hpp"

namespace nue::legacy::arm::tool::a32 {

Analysis analyse(Unit& unit, const Image& image) { return Finder(unit, image).run(); }

}  // namespace nue::legacy::arm::tool::a32
