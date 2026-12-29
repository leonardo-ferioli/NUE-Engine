#include "texture/cache.hpp"

#include <algorithm>
#include <cstdio>

namespace nue::legacy::xbox::gfx {

using namespace nue::d3d11x;
using namespace tex;

std::unique_ptr<TextureCache> make_texture_cache(Gpu& gpu, PhysicalMemory& ram, SurfaceSource* surfaces, Ids& ids) { return make_texture_cache(gpu, ram, surfaces, ids, TextureOptions{}); }
std::unique_ptr<Textures> make_texture_cache(Gpu& gpu, PhysicalMemory& ram, SurfaceSource* surfaces, Ids& ids, TextureOptions options) {
    return std::make_unique<Textures>(gpu, ram, surfaces, ids, std::move(options));
}

Textures::Textures(Gpu& gpu, PhysicalMemory& ram, SurfaceSource* surfaces, Ids& ids, TextureOptions options)
    : gpu_(gpu), ram_(ram), surfaces_(surfaces), ids_(ids), options_(std::move(options)), samplers_(gpu, ids), chip_(ram.size()) {}

Textures::~Textures() {
    for (auto& [name, e] : all_) drop(e);
    for (const Blank& b : blank_) {
        if (b.view) gpu_.destroy(ObjectKind::View, b.view.id);
        if (b.resource) gpu_.destroy(ObjectKind::Resource, b.resource.id);
    }
}

size_t Textures::NameHash::operator()(const Name& n) const { return size_t(hash_bytes(reinterpret_cast<const uint8_t*>(n.data()), sizeof n)); }

void Textures::say(const std::string& key, const std::string& text) {
    if (options_.log && said_.insert(key).second) options_.log("xbox gfx: textures: " + text);
}

// ---- a bind

TextureCache::Bound Textures::bind(const KelvinState& s, unsigned stage) {
    if (!(s.texture(stage, kTextureControl0) >> 30 & 1)) return {};
    Bound bound;
    bound.view = view_for(s, stage);
    bound.sampler = samplers_.get(sampler_of(s, stage));
    return bound;
}

ViewId Textures::view_for(const KelvinState& s, unsigned stage) {
    TextureLayout t;
    const Problem problem = texture_layout(s, stage, t);
    const uint32_t address = texture_address(s, stage);
    if (problem != Problem::None) {
        char text[160];
        const Level& l = t.level[0];
        switch (problem) {
            case Problem::UnknownFormat: std::snprintf(text, sizeof text, "colour format %02X is not known: stage %u reads black", unsigned(t.number), stage); break;
            case Problem::RowsNotFlat: std::snprintf(text, sizeof text, "a cube or a volume in rows (format %02X) does not exist: stage %u reads black", unsigned(t.number), stage); break;
            case Problem::CubeNotSquare: std::snprintf(text, sizeof text, "a cube whose faces are not square (format %02X): stage %u reads black", unsigned(t.number), stage); break;
            default: std::snprintf(text, sizeof text, "a texture of %u x %u x %u (format %02X) is too large: stage %u reads black", unsigned(l.width), unsigned(l.height), unsigned(l.depth), unsigned(t.number), stage); break;
        }
        say(std::to_string(uint32_t(problem)) + ' ' + std::to_string(t.number), text);
        return blank(t.shape);
    }

    const uint32_t inverted = frag::texture_view(s, stage).inverted;
    if (surfaces_ && t.shape == frag::Shape::Flat) {
        const ViewId target = surfaces_->as_texture(address, t.level[0].width, t.level[0].height, t.number);
        if (target && !inverted) return target;
        // The shader wants the highest bit of these channels inverted, and a target has its bytes as they are.
        if (target) say("signs", "a target is read with signed channels: from memory, which may be older than the target");
    }
    if (uint64_t(address) + t.bytes > ram_.size()) {
        char text[160];
        std::snprintf(text, sizeof text, "%u bytes at %08X (format %02X) lie outside of RAM: stage %u reads black", unsigned(t.bytes), unsigned(address), unsigned(t.number), stage);
        say("outside " + std::to_string(t.number), text);
        return blank(t.shape);
    }

    const bool indexed = t.format->bits == Bits::Index8;
    const uint64_t palette = indexed ? read_palette(s, stage) : 0;
    const Name name{address, t.number | uint32_t(t.shape) << 8 | uint32_t(t.border) << 10 | t.levels << 11 | inverted << 16 | t.axes << 20,
                    t.level[0].width, t.level[0].height, t.level[0].depth, t.pitch, uint32_t(palette), uint32_t(palette >> 32)};
    const auto [it, added] = all_.try_emplace(name);
    Entry& e = it->second;
    e.used = ++order_;
    e.frame = frame_;
    if (added) {
        e.address = address;
        e.layout = t;
        e.recipe = recipe_of(t, inverted, options_.blocks);
        if (indexed) e.recipe.row.palette = palette_.data();        // valid whenever this entry is found: the name has the number of what is in there
        if (!make(e)) {
            char text[160];
            std::snprintf(text, sizeof text, "the renderer refuses a texture of format %02X, %u x %u x %u", unsigned(t.number), unsigned(t.level[0].width), unsigned(t.level[0].height), unsigned(t.level[0].depth));
            say("refused " + std::to_string(t.number), text);
        }
    } else if (e.resource) {
        const uint64_t before = e.watch.compared();
        if (e.watch.look(ram_, chip_, frame_)) update(e);
        counted_.compared += e.watch.compared() - before;
    }
    return e.resource ? e.view : blank(t.shape);
}

uint64_t Textures::read_palette(const KelvinState& s, unsigned stage) {
    const Palette p = palette_of(s, stage);
    if (!ram_.read(p.address, palette_.data(), p.colors * 4)) {
        char text[96];
        std::snprintf(text, sizeof text, "a palette at %08X lies outside of RAM: it is black", unsigned(p.address));
        say("palette", text);
        palette_.fill(0xFF000000);
    } else {
        // A short palette repeats: only the low bits of an index count. Nobody has measured what a console makes of the others.
        for (uint32_t n = p.colors; n < 256; ++n) palette_[n] = palette_[n - p.colors];
    }
    return hash_bytes(reinterpret_cast<const uint8_t*>(palette_.data()), sizeof palette_);
}

// ---- in the renderer

const uint8_t* Textures::memory(uint32_t physical, uint32_t bytes) {
    if (const uint8_t* const there = ram_.at(physical, bytes)) return there;
    scratch_.resize(bytes);                                         // pages that the program got one by one
    ram_.read(physical, scratch_.data(), bytes);
    return scratch_.data();
}

bool Textures::make(Entry& e) {
    const TextureLayout& t = e.layout;
    const ResourceDesc d = resource_of(t, e.recipe);
    const uint32_t count = t.levels * t.faces;
    e.bytes = 0;
    for (uint32_t n = 0; n < count; ++n) e.bytes += subresource_layout(d, n).size;
    if (bytes_ + e.bytes > options_.budget) shrink(options_.budget > e.bytes ? options_.budget - e.bytes : 0);

    // The numbers first and the picture then: what the program writes in between makes the numbers wrong, and the next look sees it.
    e.watch.start(ram_, chip_, e.address, t.bytes, frame_);
    counted_.compared += t.bytes;
    if (pixels_.size() < count) pixels_.resize(count);
    std::vector<SubresourceData> data(count);
    for (uint32_t n = 0; n < count; ++n) {                          // all levels of a face, then the next face
        painter_.paint(t, e.recipe, n % t.levels, memory(e.address + t.at(n / t.levels, n % t.levels), t.level[n % t.levels].bytes), pixels_[n]);
        data[n] = pixels_[n].data();
    }
    const ResourceId resource = ids_.make<ResourceId>();
    if (!gpu_.create_resource(resource, d, data)) { e.bytes = 0; return false; }
    e.view = ids_.make<ViewId>();
    if (!gpu_.create_view(e.view, resource, view_of(t, e.recipe))) {
        gpu_.destroy(ObjectKind::Resource, resource.id);
        e.view = {};
        e.bytes = 0;
        return false;
    }
    e.resource = resource;
    bytes_ += e.bytes;
    ++counted_.made;
    return true;
}

// Only the levels that have a page which is different. The renderer's update has its place in the order of the draws: those before it keep the old picture.
void Textures::update(Entry& e) {
    const TextureLayout& t = e.layout;
    if (pixels_.empty()) pixels_.resize(1);
    for (uint32_t face = 0; face < t.faces; ++face) for (uint32_t n = 0; n < t.levels; ++n) {
        if (!e.watch.changed(t.at(face, n), t.level[n].bytes)) continue;
        painter_.paint(t, e.recipe, n, memory(e.address + t.at(face, n), t.level[n].bytes), pixels_[0]);
        gpu_.update(e.resource, face * t.levels + n, nullptr, pixels_[0].data());
        ++counted_.updated;
    }
}

// One texel, black and opaque, in the shape that the shader reads: for what is no texture.
ViewId Textures::blank(frag::Shape shape) {
    Blank& b = blank_[size_t(shape)];
    if (b.resource) return b.view;
    TextureLayout t;
    t.shape = shape;
    t.faces = shape == frag::Shape::Cube ? 6 : 1;
    const uint32_t black = 0xFF000000;
    const std::vector<SubresourceData> data(t.faces, SubresourceData{std::as_bytes(std::span(&black, 1)), 4, 4});
    b.resource = ids_.make<ResourceId>();
    b.view = ids_.make<ViewId>();
    if (!gpu_.create_resource(b.resource, resource_of(t, {}), data) || !gpu_.create_view(b.view, b.resource, view_of(t, {}))) b.view = {};
    return b.view;
}

// ---- what goes

void Textures::drop(Entry& e) {
    if (!e.resource) return;
    gpu_.destroy(ObjectKind::View, e.view.id);
    gpu_.destroy(ObjectKind::Resource, e.resource.id);
    bytes_ -= e.bytes;
    e.resource = {};
    ++counted_.dropped;
}

void Textures::shrink(uint64_t to) {
    std::vector<std::pair<uint64_t, Name>> old;
    for (const auto& [name, e] : all_) if (e.frame != frame_) old.emplace_back(e.used, name);
    std::sort(old.begin(), old.end());
    for (const auto& [used, name] : old) {
        if (bytes_ <= to) break;
        const auto it = all_.find(name);
        drop(it->second);
        all_.erase(it);
    }
}

void Textures::end_frame() {
    for (auto it = all_.begin(); it != all_.end();) {
        if (frame_ - it->second.frame < options_.keep_frames) { ++it; continue; }
        drop(it->second);
        it = all_.erase(it);
    }
    ++frame_;
    if (bytes_ > options_.budget) shrink(options_.budget);          // a frame that needed more than there is
    samplers_.end_frame();
}

TextureStatistics Textures::statistics() const {
    TextureStatistics s = counted_;
    s.textures = all_.size();
    s.bytes = bytes_;
    return s;
}

}  // namespace nue::legacy::xbox::gfx
