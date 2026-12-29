// A build without the graphics module: the layout works, nothing is drawn.
#include "draw.hpp"

namespace nue::bootui {

bool draw_available() { return false; }

nue_result draw_frame(Gpu*&, uint16_t, int, int, uint32_t, uint32_t, const std::vector<Quad>&) { return NUE_ERR_UNSUPPORTED; }

void draw_release(Gpu*&, bool) {}

}  // namespace nue::bootui
