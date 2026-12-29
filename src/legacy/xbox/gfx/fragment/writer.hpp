// A fragment shader that is being written: what vertex/code.hpp has for values and formulas, and beside it the inputs, textures and ends of a fragment.
#pragma once
#include "fragment/texture_view.hpp"
#include "vertex/code.hpp"

namespace nue::legacy::xbox::gfx::frag {

using vtx::Code;
using vtx::Cond;
using vtx::Val;
using vtx::join;
using vtx::pick;

class Writer {
public:
    Writer();
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;

    Code c;

    Val input(uint32_t location, bool flat = false);
    Val texture_coordinate(uint32_t stage) { return input(5 + stage); }
    Cond front_facing();
    Val inverse_w();                                                // 1 / w of the fragment, as the rasteriser has it
    Val stage_row(uint32_t stage, uint32_t row);

    // The texture of a stage, whole texels as they come. `at` has 2 components for a flat texture and 3 for the others. Level 0 alone does not need derivatives.
    Val sample(uint32_t stage, Shape shape, Val at, bool level0 = false);

    // The fragment is not drawn where one of the conditions given here holds. The code goes on, so that the textures after it keep their derivatives; the end decides.
    void kill_if(Cond c);

    // `depth`: 0 to 1, or null.
    nue::d3d11x::TranslatedShader finish(Val color, const Val* depth);

private:
    struct Texture { spv::Id type = 0, image = 0, sampler = 0; };
    const Texture& texture(uint32_t stage, Shape shape);
    void bind(spv::Id variable, nue::d3d11x::ShaderBinding binding);
    spv::Id builtin(uint32_t which, spv::Id type);

    nue::d3d11x::TranslatedShader made_;
    std::map<uint32_t, spv::Id> inputs_;                            // by location
    std::map<uint32_t, spv::Id> builtins_;
    std::array<Texture, 4> textures_{};
    Cond killed_;
};

Val limit(Val v, float low, float high);                            // `low` for what is not a number
Val nearest(Val v);                                                 // whole number
Cond all_of(Cond c);
Cond any_of(Cond c);
Cond truth(Code& c, bool value);
// The chip's comparisons: 0 never, 1 less, 2 equal, 3 less or equal, 4 greater, 5 not equal, 6 greater or equal, 7 always.
Cond compare(uint32_t function, Val a, Val b);

}  // namespace nue::legacy::xbox::gfx::frag
