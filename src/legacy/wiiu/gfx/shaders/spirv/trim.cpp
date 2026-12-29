// The registers are the state of the whole processor; a program depends on few of their bits. What it does not depend on is cleared, so that two draws with the same program and
// different state share the translation.
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "shaders/spirv/scan.hpp"

#include <algorithm>

namespace nue::legacy::wiiu::latte {

using d3d11x::Stage;

namespace {

void trim_vertex_inputs(ShaderKey& key, const translation::Uses& uses) {
    for (uint32_t& s : key.semantics) s &= 0xFF;
    // Attributes that the program has no register for, and registers that no attribute comes to.
    const auto is_read = [&](const Fetch& f) { return f.to_register || std::find(key.semantics.begin(), key.semantics.end(), f.semantic) != key.semantics.end(); };
    key.fetch.erase(std::remove_if(key.fetch.begin(), key.fetch.end(), [&](const Fetch& f) { return !is_read(f); }), key.fetch.end());
    for (uint32_t& s : key.semantics) if (std::none_of(key.fetch.begin(), key.fetch.end(), [&](const Fetch& f) { return !f.to_register && f.semantic == s; })) s = 0xFF;
    for (uint32_t n = 0; n < 2; ++n) {
        const bool by_fetch = std::any_of(key.fetch.begin(), key.fetch.end(), [&](const Fetch& f) { return f.per_instance && f.step == n + 1; });
        if (!by_fetch && !(uses.first[0] >> (n + 1) & 1)) key.step_rates[n] = 0;
    }
}

void trim_pixel(ShaderKey& key, const translation::Uses& uses) {
    const uint32_t inputs = std::min(key.input_control[0] & 63, 32u);
    key.input_control[0] &= 0x03FFFF3F;                    // without BARYC_*, which choose what the interpolators compute
    key.input_control[1] &= 0x01001F01;
    const bool sprites = key.primitive == 1 && (key.interpolation >> 1 & 1);
    key.interpolation &= sprites ? 0x7FFF : 1;
    for (uint32_t n = 0; n < key.semantics.size(); ++n) key.semantics[n] = n < inputs ? key.semantics[n] & (sprites ? 0x00061FFFu : 0x00041FFFu) : 0;
    // Of the vertex program's parameters only the places of those that are read matter.
    for (uint32_t p = 0; p < 40; ++p) {
        const uint32_t at = p % 4 * 8, semantic = key.outputs[p / 4] >> at & 0xFF;
        bool read = false;
        for (uint32_t n = 0; n < inputs; ++n) read = read || (key.semantics[n] & 0xFF) == semantic;
        if (!read) key.outputs[p / 4] |= 0xFFu << at;
    }
    key.export_control = uses.exports_depth ? key.export_control & 0x103 : 0;
    key.alpha_test = (key.alpha_test >> 3 & 1) && !(key.alpha_test >> 8 & 1) ? key.alpha_test & 15 : 0;
    key.color_control &= 2;
    for (uint32_t n = 0; n < 8; ++n) if (!(key.output_control >> (n * 4) & 15)) key.targets[n] = 0;
}

}  // namespace

void trim(ShaderKey& key) {
    microcode::Program program;
    translation::Uses uses;
    if (!microcode::decode(key.code, program, nullptr)) return;                        // translate() will say what is wrong with it
    translation::scan(program, uses);
    if (key.stage == Stage::Geometry) {
        microcode::Program copy;
        if (!microcode::decode(key.rings.copy, copy, nullptr)) return;
        translation::scan(copy, uses);
    }
    const bool pixel = key.stage == Stage::Pixel, geometry = key.stage == Stage::Geometry, vertex = key.stage == Stage::Vertex, stream = key.stage == Stage::Compute;
    for (uint32_t n = 0; n < key.textures.size(); ++n) if (!(uses.textures >> n & 1)) key.textures[n] = kTexture2D;
    key.uniform_registers = false;                         // the instructions say which constants they read
    if (!uses.indexed) key.registers = 0;
    if (!geometry) key.primitive = key.primitive == 1 && !stream ? 1 : 0;

    if (vertex || stream) trim_vertex_inputs(key, uses);
    else { key.fetch.clear(); key.step_rates = {}; }
    if (pixel) trim_pixel(key, uses);
    else {
        key.input_control[0] = key.input_control[1] = key.export_control = key.alpha_test = key.color_control = 0;
        key.interpolation = 1;
        key.targets = {};
    }
    if (geometry) key.semantics.fill(0xFF);
    const bool exports = geometry || (vertex && !key.rings.vertex_item);              // something comes out for the rasteriser
    if (!pixel) {
        key.output_control = exports ? key.output_control & 0x00FDFFFF : 0;           // without the edge flag
        if (!exports) key.outputs.fill(0xFFFFFFFF);
    }
    key.clip_control = exports ? key.clip_control & (1u << 19) : 0;
    if (!geometry) { const uint32_t item = vertex ? key.rings.vertex_item : 0; key.rings = {}; key.rings.vertex_item = item; }
    if (!stream) key.stream = {};
}

}  // namespace nue::legacy::wiiu::latte
