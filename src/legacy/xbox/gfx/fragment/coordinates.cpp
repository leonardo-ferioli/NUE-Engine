#include "fragment/coordinates.hpp"

namespace nue::legacy::xbox::gfx::frag {
namespace {
// On an edge of the first face renderers do not agree which face a direction meets. Just inside of it they do, and the texel is the same up to 2048 of them in a row.
constexpr float kInside = 1.0f - 0x1p-12f;
}

Val cube_direction(Val v) { return select(all_of(v == 0.0f), join({v.code->number(1), v.code->number(kInside), v.code->number(kInside)}), v); }

// The first face looks along +x: s grows with -z and t with -y.
Val plane_on_cube(Val at) {
    Code& c = *at.code;
    const Val s = (at[0] + 1.0f) * 0.5f, t = (-at[1] + 1.0f) * 0.5f;
    const Val across = (s - round_down(s)) * 2.0f - 1.0f, down = (t - round_down(t)) * 2.0f - 1.0f;
    return join({c.number(1), down * -kInside, across * -kInside});
}

// A coordinate of a face goes from -1 to 1 there, times the longest component of the direction: s becomes s * scale + offset, and so that one scale * v + shift * longest. The
// signs are those with which each face looks along its axes.
Val inside_border(Val d, Val scale, Val offset) {
    const Val size = absolute(d), shift = scale + offset * 2.0f - 1.0f, x = d[0], y = d[1], z = d[2];
    const Cond on_x = (size[0] > size[1]) & (size[0] > size[2]), on_y = (size[1] > size[0]) & (size[1] > size[2]);
    const Val face_x = join({x, y * scale[1] - size[0] * shift[1], z * scale[0] - x * shift[0]});
    const Val face_y = join({x * scale[0] + size[1] * shift[0], y, z * scale[1] + y * shift[1]});
    const Val face_z = join({x * scale[0] + z * shift[0], y * scale[1] - size[2] * shift[1], z});
    return select(on_x, face_x, select(on_y, face_y, face_z));
}

Val cube_on_plane(Val d) {
    Code& c = *d.code;
    const Val size = absolute(d), x = d[0], y = d[1], z = d[2];
    const Cond on_x = (size[0] > size[1]) & (size[0] > size[2]), on_y = (size[1] > size[0]) & (size[1] > size[2]);
    const Val u = select(on_x, select(x > 0.0f, -z, z), select(on_y, x, select(z > 0.0f, x, -x)));
    const Val v = select(on_y, select(y > 0.0f, -z, z), y);
    const Val length = select(on_x, size[0], select(on_y, size[1], size[2])), by = select(length == 0.0f, c.number(1), length);
    return join({u / by, v / by, c.number(0)});
}

}  // namespace nue::legacy::xbox::gfx::frag
