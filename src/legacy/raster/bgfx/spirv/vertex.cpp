#include "vertex.hpp"

namespace nue::legacy::raster::spirv {

Words vertex_module() {
    Writer w;
    const Id four = w.type_floats(4), one = w.type_float();
    // bgfx's OpenGL and Metal renderers find the inputs by these names, Vulkan by their order in the container.
    const Id position = w.located(Storage::input, four, 0, "a_position");
    const Id color0 = w.located(Storage::input, four, 1, "a_color0"), color1 = w.located(Storage::input, four, 2, "a_color1");
    const Id texcoord = w.located(Storage::input, four, 3, "a_texcoord0"), extra = w.located(Storage::input, four, 4, "a_texcoord1");
    const Id out[kVaryings] = {w.located(Storage::output, four, kColor0, "v_color0"), w.located(Storage::output, four, kColor1, "v_color1"),
                               w.located(Storage::output, four, kTexcoord, "v_texcoord"), w.located(Storage::output, four, kExtra, "v_extra")};
    const Id place = w.built_in(Storage::output, four, BuiltIn::position, "gl_Position"), size = w.built_in(Storage::output, one, BuiltIn::point_size, "gl_PointSize");
    const Id block = w.block(kVertexBlock, kVertexVectors, kVertexBlockName);

    auto lane = [&](Id v, uint32_t n) { return w.value(Code::composite_extract, one, {v, n}); };
    auto sum = [&](Id a, Id b) { return w.value(Code::f_add, one, {a, b}); };
    auto product = [&](Id a, Id b) { return w.value(Code::f_mul, one, {a, b}); };
    const Id at = w.load(four, position), view = w.block_vector(block, 0), range = w.block_vector(block, 1);
    const Id width = lane(at, 3);
    const Id x = sum(product(lane(at, 0), lane(view, 0)), product(width, lane(view, 2)));
    const Id y = sum(product(lane(at, 1), lane(view, 1)), product(width, lane(view, 3)));
    const Id biased = sum(lane(at, 2), product(lane(range, 2), width));
    const Id z = sum(product(biased, lane(range, 0)), product(width, lane(range, 1)));
    w.store(place, w.value(Code::composite_construct, four, {x, y, z, width}));
    w.store(size, w.real(1));
    const Id in[kVaryings] = {color0, color1, texcoord, extra};
    for (uint32_t n = 0; n < kVaryings; ++n) w.store(out[n], w.load(four, in[n]));
    return w.finish(Model::vertex, {});
}

}  // namespace nue::legacy::raster::spirv
