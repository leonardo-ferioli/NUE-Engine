// What the tests of texture/ share: a console's memory with textures in it, the words of a stage, and a renderer that keeps count of what it is given.
#pragma once
#include "nue_test.h"
#include "texture/cache.hpp"

#include "nue_legacy/d3d11x/null_gpu.hpp"

#include <map>

namespace xbox_test {

namespace gfx = nue::legacy::xbox::gfx;
namespace tex = nue::legacy::xbox::gfx::tex;
namespace d3d = nue::d3d11x;
using nue::legacy::xbox::kPage;

class CountingGpu final : public d3d::NullGpu {
public:
    struct View { d3d::ResourceId resource; d3d::ViewDesc desc; };
    unsigned created = 0, updated = 0;
    bool refuse = false;
    std::map<uint32_t, d3d::ResourceDesc> resources;                // what is there now
    std::map<uint32_t, View> views;
    std::map<uint32_t, d3d::SamplerDesc> samplers;
    unsigned uploads() const { return created + updated; }

    bool create_resource(d3d::ResourceId id, const d3d::ResourceDesc& d, std::span<const d3d::SubresourceData> data) override {
        if (refuse) return false;
        ++created;
        resources[id.id] = d;
        return NullGpu::create_resource(id, d, data);
    }
    bool create_view(d3d::ViewId id, d3d::ResourceId resource, const d3d::ViewDesc& d) override {
        views[id.id] = {resource, d};
        return NullGpu::create_view(id, resource, d);
    }
    bool create_sampler(d3d::SamplerId id, const d3d::SamplerDesc& d) override {
        samplers[id.id] = d;
        return NullGpu::create_sampler(id, d);
    }
    void update(d3d::ResourceId id, uint32_t sub, const d3d::Box* box, const d3d::SubresourceData& data) override {
        ++updated;
        NullGpu::update(id, sub, box, data);
    }
    void destroy(d3d::ObjectKind::Value kind, uint32_t id) override {
        if (kind == d3d::ObjectKind::Resource) resources.erase(id);
        if (kind == d3d::ObjectKind::View) views.erase(id);
        if (kind == d3d::ObjectKind::Sampler) samplers.erase(id);
        NullGpu::destroy(kind, id);
    }

    const d3d::ResourceDesc& resource_of(d3d::ViewId view) const { return resources.at(views.at(view.id).resource.id); }
    // One pixel of a level of a face, as the number that its bytes are.
    uint32_t pixel(d3d::ViewId view, uint32_t x, uint32_t y = 0, uint32_t z = 0, uint32_t level = 0, uint32_t face = 0) const {
        const View& v = views.at(view.id);
        const d3d::ResourceDesc& d = resources.at(v.resource.id);
        const d3d::SubresourceLayout l = d3d::subresource_layout(d, face * d.mips + level);
        const uint32_t bytes = d3d::format_info(d.format).bytes;
        uint32_t value = 0;
        std::memcpy(&value, memory(v.resource).data() + l.offset + size_t(z) * l.slice_pitch + size_t(y) * l.row_pitch + size_t(x) * bytes, bytes);
        return value;
    }
};

// The words of one stage. What a test does not name is a texture of A8R8G8B8 with one level, no border texels, linear filters and repeated edges.
struct StageWords {
    uint32_t address = 0, number = 0x06;
    uint32_t log_width = 3, log_height = 3, log_depth = 0, levels = 1, dimensions = 2;
    bool cube = false, border = false, second_object = false;
    uint32_t width = 0, height = 0, pitch = 0;                      // of formats in rows
    uint32_t palette = 0, filter = 2u << 16 | 2u << 24, modes = 1u | 1u << 8 | 1u << 16, border_color = 0;
    uint32_t least = 0, most = 0xFFF, taps = 0;
    bool on = true;

    uint32_t format() const {
        return (second_object ? 2u : 1u) | (cube ? 4u : 0u) | (border ? 0u : 8u) | dimensions << 4 | number << 8 | levels << 16 | log_width << 20 | log_height << 24 | log_depth << 28;
    }
    void put(gfx::KelvinState& s, unsigned stage = 0) const {
        const auto word = [&](uint32_t method, uint32_t value) { s.registers[(method + 0x40 * stage) / 4] = value; };
        word(gfx::kTextureOffset, address);
        word(gfx::kTextureFormat, format());
        word(gfx::kTextureAddress, modes);
        word(gfx::kTextureControl0, (on ? 1u << 30 : 0u) | least << 18 | most << 6 | taps << 4);
        word(gfx::kTextureControl1, pitch << 16);
        word(gfx::kTextureFilter, filter);
        word(gfx::kTextureImageRect, width << 16 | height);
        word(gfx::kTexturePalette, palette);
        word(gfx::kTextureBorderColor, border_color);
    }
};

struct TextureScene {
    explicit TextureScene(uint32_t ram_bytes = 1u << 20, gfx::TextureOptions options = {}, gfx::SurfaceSource* surfaces = nullptr) : bytes(ram_bytes), ram(bytes.data(), ram_bytes) {
        options.log = [this](const std::string& text) { logged.push_back(text); std::printf("  log: %s\n", text.c_str()); };
        cache = gfx::make_texture_cache(gpu, ram, surfaces, ids, std::move(options));
    }
    std::vector<uint8_t> bytes, elsewhere;
    nue::legacy::xbox::PhysicalMemory ram;
    CountingGpu gpu;
    gfx::Ids ids;
    std::vector<std::string> logged;
    std::unique_ptr<gfx::Textures> cache;
    gfx::KelvinState state;

    // Gives every page a place of its own, with another page's worth of something else behind it: what a program gets from NtAllocateVirtualMemory.
    void scatter() {
        const uint32_t pages = ram.size() / kPage;
        elsewhere.assign(size_t(pages) * 2 * kPage, 0xEE);
        for (uint32_t n = 0; n < pages; ++n) {
            uint8_t* const place = elsewhere.data() + size_t(pages - 1 - n) * 2 * kPage;
            std::memcpy(place, ram.at(n * kPage, kPage), kPage);
            ram.set_page(n, place);
        }
    }
    template <class T> void put(uint32_t address, const T& value) { CHECK(ram.write(address, &value, sizeof value)); }
    void fill(uint32_t address, uint32_t words, uint32_t seed) { for (uint32_t n = 0; n < words; ++n) ram.write32(address + 4 * n, (seed + n) * 0x9E3779B1u); }

    d3d::ViewId bind(const StageWords& words, unsigned stage = 0) {
        words.put(state, stage);
        return cache->bind(state, stage).view;
    }
};

}  // namespace xbox_test
