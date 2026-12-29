#include "fragment/finish.hpp"

#include "fragment/layout.hpp"

namespace nue::legacy::xbox::gfx::frag {

// Bytes are compared, as they would be written.
void alpha_test(Writer& w, uint32_t function, Val color) {
    if (function == 7) return;
    const Val reference = w.c.row(kRowFinish)[0], alpha = round_down(color[3] * 255.0f + 0.5f);
    w.kill_if(!compare(function, alpha, reference));
}

// A negative depth is the farthest one, and so is what lies behind that; a buffer of whole numbers drops the fraction. Measured on the console.
Val written_depth(Writer& w, Val depth, bool fractions) {
    const Val farthest = w.c.row(kRowFinish)[1];
    const Val inside = select(depth < 0.0f, farthest, least(depth, farthest));
    return greatest(fractions ? inside : round_down(inside), w.c.number(0)) / farthest;
}

}  // namespace nue::legacy::xbox::gfx::frag
