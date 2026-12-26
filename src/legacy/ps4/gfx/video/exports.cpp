// gfx/video: libSceVideoOut. Package ps4-gfx-video. Nothing is here yet: an import of it stops the title with its name.
#include "module.hpp"

namespace nue::legacy::ps4::gfx {

void add_video() {}
void stop_video() {}
void flip_from_gpu(int32_t, int32_t, uint32_t, int64_t) {}
bool flip_is_pending(int32_t, int32_t) { return false; }

}  // namespace nue::legacy::ps4::gfx
