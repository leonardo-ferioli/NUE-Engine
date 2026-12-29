// The three functions of the interface: a key from the state, a shader from a key; the constants are in constants.cpp.
#include "interface.hpp"

#include "fragment/combiners.hpp"
#include "fragment/finish.hpp"
#include "fragment/flags.hpp"
#include "fragment/stage_programs.hpp"
#include "fragment/writer.hpp"

namespace nue::legacy::xbox::gfx {

Key fragment_key(const KelvinState& state) {
    Key key;
    append(frag::flags_of(state), key);
    return key;
}

nue::d3d11x::TranslatedShader fragment_shader(const Key& key) {
    using namespace frag;
    const Flags flags = read_flags(key);
    Writer w;
    const Stages stages = run_stages(w, flags);
    const Val color = combine(w, flags, stages.color);
    alpha_test(w, flags.alpha_test, color);
    if (!flags.writes_depth()) return w.finish(color, nullptr);
    const Val depth = written_depth(w, flags.depth_is_w ? w.c.number(1) / w.inverse_w() : stages.depth, flags.depth_float);
    return w.finish(color, &depth);
}

}  // namespace nue::legacy::xbox::gfx
