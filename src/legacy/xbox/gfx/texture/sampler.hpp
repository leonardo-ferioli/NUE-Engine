// How a stage reads its texture, as a sampler of the renderer. fragment/README.md says which filters the shader does itself: there the sampler only has to give texels.
#pragma once
#include "interface.hpp"

#include <unordered_map>

namespace nue::legacy::xbox::gfx::tex {

nue::d3d11x::SamplerDesc sampler_of(const KelvinState& state, unsigned stage);

// kTextureBorderColor as the texture's own channels arrive in the shader.
std::array<float, 4> border_of(const KelvinState& state, unsigned stage);

// One sampler for each description, whoever asks.
class Samplers {
public:
    explicit Samplers(nue::d3d11x::Gpu& gpu, Ids& ids) : gpu_(gpu), ids_(ids) {}
    ~Samplers();
    Samplers(const Samplers&) = delete;
    Samplers& operator=(const Samplers&) = delete;
    nue::d3d11x::SamplerId get(const nue::d3d11x::SamplerDesc& description);
    // Renderers have few of them (Vulkan promises 4000), and a border colour that changes every frame makes new ones: above `kMost` those that this frame did not use go.
    void end_frame();
    size_t count() const { return all_.size(); }
    static constexpr size_t kMost = 1024;

private:
    using Words = std::array<uint32_t, 13>;
    struct Hash { size_t operator()(const Words& w) const; };
    struct Entry { nue::d3d11x::SamplerId id; uint64_t frame = 0; };
    static Words words_of(const nue::d3d11x::SamplerDesc& d);
    nue::d3d11x::Gpu& gpu_;
    Ids& ids_;
    std::unordered_map<Words, Entry, Hash> all_;
    uint64_t frame_ = 0;
};

}  // namespace nue::legacy::xbox::gfx::tex
