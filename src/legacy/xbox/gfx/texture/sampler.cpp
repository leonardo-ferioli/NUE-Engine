#include "texture/sampler.hpp"

#include "fragment/texture_view.hpp"
#include "texture/convert.hpp"
#include "texture/hash.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::gfx::tex {
namespace {

using namespace nue::d3d11x;

// Bits of D3D11_FILTER. The adapter reads them one by one, so anisotropy with nearest texels, which has no name in Direct3D, can be asked for.
constexpr uint32_t LinearLevels = 1, LinearLarger = 4, LinearSmaller = 0x10, Anisotropic = 0x40;
constexpr uint32_t Wrap = 1, Mirror = 2, Clamp = 3, Border = 4;

// 1 wrap, 2 mirror, 3 clamp to the last texel, 4 border. 5 is OpenGL's old clamp: like 3 with the nearest filter; with a linear one the console mixes half of the border's
// colour into the very edge, for which a sampler of today has no mode. Bits 4 to 7 (cylinder wrap) repeat the coordinate between two vertices of a triangle, not the texture.
uint32_t address(uint32_t code) {
    switch (code & 7) {
        case 2: return Mirror;
        case 3: case 5: return Clamp;
        case 4: return Border;
        default: return Wrap;
    }
}

}  // namespace

SamplerDesc sampler_of(const KelvinState& s, unsigned stage) {
    const uint32_t filter = s.texture(stage, kTextureFilter), control = s.texture(stage, kTextureControl0), format = s.texture(stage, kTextureFormat), modes = s.texture(stage, kTextureAddress);
    const frag::TextureView view = frag::texture_view(s, stage);
    const uint32_t number = frag::texture_format(format), smaller = filter >> 16 & 63, larger = filter >> 24 & 15;
    const bool depth = view.texels == frag::Texels::DepthFixed || view.texels == frag::Texels::DepthFloat;

    SamplerDesc d;
    // 1 nearest and 2 linear on level 0; 3 and 4 the same on the nearest level; 5 and 6 between two levels; 7 the kernel. To magnify: 1, 2, and 4 for the kernel. The two
    // kernels are done in the shader for flat textures, and are the linear filter for the others.
    const bool small_linear = smaller == 2 || smaller == 4 || smaller == 6 || smaller == 7, large_linear = larger == 2 || larger == 4;
    // A depth is compared before it is filtered, so the shader wants the texels themselves.
    d.filter = depth ? 0 : (small_linear ? LinearSmaller : 0) | (large_linear ? LinearLarger : 0);
    // On the console more taps are taken with the nearest filter as well.
    const uint32_t taps = 1u << (control >> 4 & 3);
    if (taps > 1 && !depth) { d.filter |= Anisotropic; d.max_anisotropy = taps; }

    const float least = float(control >> 18 & 0xFFF) / 256.0f, most = float(control >> 6 & 0xFFF) / 256.0f;
    const bool levels = smaller >= 3 && smaller <= 6 && !depth && color_format(number).layout != Layout::Linear && (format >> 16 & 15) > 1 && most > 0;
    if (levels) {
        if (smaller >= 5) d.filter |= LinearLevels;
        d.min_lod = least;
        d.max_lod = std::max(least, most);
    } else {
        // Level 0 only, and still the choice between the two filters: at 0 a renderer always magnifies, and a quarter of a level is rounded to none.
        d.min_lod = 0;
        d.max_lod = 0.25f;
    }
    if (levels || (small_linear != large_linear && !depth)) {
        const int32_t bias = int32_t(filter & 0x1FFF) - (filter & 0x1000 ? 0x2000 : 0);         // 5.8 with a sign
        d.mip_bias = float(bias) / 256.0f;
    }

    // Around a cube a renderer filters over the edges of the faces, whatever the modes are.
    const bool cube = view.shape == frag::Shape::Cube;
    d.address_u = cube ? Clamp : address(modes);
    d.address_v = cube ? Clamp : address(modes >> 8);
    d.address_w = view.shape == frag::Shape::Volume ? address(modes >> 16) : Clamp;
    if (d.address_u == Border || d.address_v == Border || d.address_w == Border) d.border = border_of(s, stage);
    d.comparison = Comparison::Never;                               // the shader compares: fragment/sampling.cpp
    return d;
}

// The colour is A8R8G8B8 for every format, also for those with 16 bits in a channel (measured with YB16YA16): there its bytes stand where the shader takes them apart. For
// a depth its red is the part of the greatest depth: nobody has measured one that is neither 0 nor white.
std::array<float, 4> border_of(const KelvinState& s, unsigned stage) {
    const frag::TextureView view = frag::texture_view(s, stage);
    const uint32_t argb = s.texture(stage, kTextureBorderColor) ^ flip_of(view.inverted);
    const auto byte = [argb](unsigned shift) { return argb >> shift & 0xFF; };
    switch (view.texels) {
        case frag::Texels::Y16: return {float(byte(8) << 8 | byte(0)) / 65535.0f, 0, 0, 1};
        case frag::Texels::YB16YA16: return {float(byte(8) << 8 | byte(0)) / 65535.0f, float(byte(24) << 8 | byte(16)) / 65535.0f, 0, 1};
        case frag::Texels::DepthFixed:
        case frag::Texels::DepthFloat: return {float(byte(16)) / 255.0f, 0, 0, 1};
        case frag::Texels::Color: break;
    }
    return {float(byte(16)) / 255.0f, float(byte(8)) / 255.0f, float(byte(0)) / 255.0f, float(byte(24)) / 255.0f};
}

Samplers::~Samplers() { for (const auto& [words, e] : all_) if (e.id) gpu_.destroy(ObjectKind::Sampler, e.id.id); }

Samplers::Words Samplers::words_of(const SamplerDesc& d) {
    Words w{d.filter, d.address_u, d.address_v, d.address_w, d.max_anisotropy, uint32_t(d.comparison)};
    const float numbers[7] = {d.mip_bias, d.min_lod, d.max_lod, d.border[0], d.border[1], d.border[2], d.border[3]};
    std::memcpy(&w[6], numbers, sizeof numbers);
    return w;
}
size_t Samplers::Hash::operator()(const Words& w) const { return size_t(hash_bytes(reinterpret_cast<const uint8_t*>(w.data()), sizeof w)); }

SamplerId Samplers::get(const SamplerDesc& d) {
    const auto [it, added] = all_.try_emplace(words_of(d));
    Entry& e = it->second;
    if (added) {
        e.id = ids_.make<SamplerId>();
        if (!gpu_.create_sampler(e.id, d)) e.id = {};
    }
    e.frame = frame_;
    return e.id;
}

void Samplers::end_frame() {
    if (all_.size() > kMost) {
        for (auto it = all_.begin(); it != all_.end();) {
            if (it->second.frame == frame_) { ++it; continue; }
            if (it->second.id) gpu_.destroy(ObjectKind::Sampler, it->second.id.id);
            it = all_.erase(it);
        }
    }
    ++frame_;
}

}  // namespace nue::legacy::xbox::gfx::tex
