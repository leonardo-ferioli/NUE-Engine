// The textures of the four stages in the renderer. interface.hpp has the four functions that the draws call; here is what a host may set, and what it can look at.
#pragma once
#include "interface.hpp"
#include "texture/picture.hpp"
#include "texture/sampler.hpp"
#include "texture/watch.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace nue::legacy::xbox::gfx {

struct TextureOptions {
    uint64_t budget = 512ull << 20;                                 // bytes in the renderer. Above it goes what was not used for the longest time, but never what this frame used
    uint32_t keep_frames = 120;                                     // a texture that nobody bound for so many frames goes
    bool blocks = true;                                             // the renderer has BC1 to BC3. False: they are decoded here
    std::function<void(const std::string&)> log{};                  // DeviceHost::log; each message once
};
struct TextureStatistics {
    uint64_t textures = 0, bytes = 0;                               // now
    uint64_t made = 0, updated = 0, dropped = 0;                    // since the start: textures made, levels given again because the memory changed, textures that went
    uint64_t compared = 0;                                          // bytes of the console's memory read to find out about changes
};

class Textures final : public TextureCache {
public:
    Textures(nue::d3d11x::Gpu& gpu, PhysicalMemory& ram, SurfaceSource* surfaces, Ids& ids, TextureOptions options);
    ~Textures() override;
    Textures(const Textures&) = delete;
    Textures& operator=(const Textures&) = delete;
    Bound bind(const KelvinState& state, unsigned stage) override;
    void changed(uint32_t physical, uint32_t bytes) override { chip_.add(physical, bytes); }
    void end_frame() override;
    TextureStatistics statistics() const;

private:
    // Everything that the renderer's texture depends on, but for the bytes at its address.
    using Name = std::array<uint32_t, 8>;
    struct NameHash { size_t operator()(const Name& n) const; };
    struct Entry {
        nue::d3d11x::ResourceId resource;                           // null: the renderer refused it
        nue::d3d11x::ViewId view;
        tex::TextureLayout layout;
        tex::Recipe recipe;
        tex::Watch watch;
        uint32_t address = 0;
        uint64_t bytes = 0;                                         // in the renderer
        uint64_t frame = 0, used = 0;                               // the last bind: its frame, and its place in the order of all binds
    };

    nue::d3d11x::ViewId view_for(const KelvinState& state, unsigned stage);
    bool make(Entry& e);
    void update(Entry& e);
    const uint8_t* memory(uint32_t physical, uint32_t bytes);       // in one piece; valid until the next call
    uint64_t read_palette(const KelvinState& state, unsigned stage);        // into palette_; its number
    nue::d3d11x::ViewId blank(frag::Shape shape);
    void drop(Entry& e);
    void shrink(uint64_t to);
    void say(const std::string& key, const std::string& text);

    nue::d3d11x::Gpu& gpu_;
    PhysicalMemory& ram_;
    SurfaceSource* const surfaces_;
    Ids& ids_;
    const TextureOptions options_;
    std::unordered_map<Name, Entry, NameHash> all_;
    tex::Samplers samplers_;
    tex::ChipWrites chip_;
    tex::Painter painter_;
    std::vector<tex::Pixels> pixels_;                               // scratch, one for each level that is given at once
    std::vector<uint8_t> scratch_;
    std::array<uint32_t, 256> palette_{};
    struct Blank { nue::d3d11x::ResourceId resource; nue::d3d11x::ViewId view; };
    std::array<Blank, 3> blank_{};                                  // by shape
    std::unordered_set<std::string> said_;
    uint64_t frame_ = 1, order_ = 0, bytes_ = 0;
    TextureStatistics counted_;
};

// The one of interface.hpp, with options: the draw part gives it the machine's log and what the host set.
std::unique_ptr<Textures> make_texture_cache(nue::d3d11x::Gpu& gpu, PhysicalMemory& ram, SurfaceSource* surfaces, Ids& ids, TextureOptions options);

}  // namespace nue::legacy::xbox::gfx
