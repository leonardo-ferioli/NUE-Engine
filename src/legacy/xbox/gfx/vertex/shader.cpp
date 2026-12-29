// The three functions of interface.hpp on shaders: which one, how it is written, what it is given.
#include "vertex/fixed.hpp"
#include "vertex/program.hpp"
#include "vertex/program_decode.hpp"

namespace nue::legacy::xbox::gfx {

// The words of the flags; behind them, those of a program.
Key vertex_key(const KelvinState& state, uint32_t attributes) {
    vtx::Flags flags = vtx::flags_of(state);
    Key words;
    if (flags.program) words = vtx::program_words(state.program, state.get(kProgramStart));
    flags.attributes = attributes & 0xFFFF & (flags.program ? vtx::attributes_read(words) : vtx::attributes_read(flags));
    Key key;
    key.reserve(vtx::kWordsOfFlags + words.size());
    append(flags, key);
    key.insert(key.end(), words.begin(), words.end());
    return key;
}

nue::d3d11x::TranslatedShader vertex_shader(const Key& key) {
    const vtx::Flags flags = vtx::read_flags(key);
    if (!flags.program) return vtx::fixed_shader(flags);
    return vtx::program_shader(flags, std::span<const uint32_t>(key).subspan(vtx::kWordsOfFlags));
}

}  // namespace nue::legacy::xbox::gfx
