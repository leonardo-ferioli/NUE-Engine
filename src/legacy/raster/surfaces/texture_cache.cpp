#include "nue_legacy/raster/surfaces.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::raster {

uint64_t hash_memory(std::span<const uint8_t> bytes, uint64_t start) {
    uint64_t hash = start;
    // A product only carries upwards, so the plain FNV-1a on whole words cannot tell a picture from one where the topmost bit of two words changed: an alpha bit of every second pixel. The shift brings the
    // upper half down.
    auto word = [&](uint64_t v) { hash = (hash ^ v) * 0x100000001B3ull; hash ^= hash >> 32; };
    size_t at = 0;
    for (; at + 8 <= bytes.size(); at += 8) {
        uint64_t v;
        std::memcpy(&v, bytes.data() + at, 8);
        word(v);
    }
    if (at < bytes.size()) {
        uint64_t v = 0;
        std::memcpy(&v, bytes.data() + at, bytes.size() - at);
        word(v);
    }
    word(bytes.size());
    return hash;
}

// A decoded picture. Memory at several places may hold it, and memory that changes back finds it again.
struct TextureCache::Entry {
    uint64_t key = 0, hash = 0;
    size_t size = 0;                                   // of the guest's bytes
    Texture texture;
    uint64_t device_bytes = 0;
    uint32_t last_used = 0;
    std::vector<std::multimap<uint32_t, Place>::iterator> places;
};

TextureCache::TextureCache(Device& device, uint64_t budget_bytes, bool check_every_frame, uint32_t keep_frames)
    : device_(device), budget_(budget_bytes), every_frame_(check_every_frame), keep_frames_(keep_frames) {}
TextureCache::~TextureCache() { clear(); }

Texture TextureCache::get(uint64_t key, uint32_t address, std::span<const uint8_t> memory, const std::function<Image()>& decode) {
    const size_t size = memory.size();
    auto place = places_.end();
    for (auto [i, last] = places_.equal_range(address); i != last; ++i) if (i->second.entry->key == key && i->second.entry->size == size) { place = i; break; }
    if (place != places_.end() && !place->second.written && (!every_frame_ || place->second.looked == frame_)) {
        place->second.entry->last_used = frame_;
        return place->second.entry->texture;
    }

    const uint64_t hash = hash_memory(memory);
    Entry* entry = nullptr;
    for (auto [i, last] = entries_.equal_range(key); i != last; ++i) if (i->second->hash == hash && i->second->size == size) { entry = i->second.get(); break; }
    if (!entry) entry = &make(key, hash, size, decode);
    if (place == places_.end()) {
        place = places_.emplace(address, Place{});
        largest_ = std::max(largest_, size);
    } else if (place->second.entry != entry) {
        std::erase(place->second.entry->places, place);
        place->second.entry = nullptr;
    }
    if (place->second.entry != entry) {
        place->second.entry = entry;
        entry->places.push_back(place);
    }
    place->second.looked = frame_;
    place->second.written = false;
    entry->last_used = frame_;
    return entry->texture;
}

TextureCache::Entry& TextureCache::make(uint64_t key, uint64_t hash, size_t size, const std::function<Image()>& decode) {
    const Image image = decode();
    auto entry = std::make_unique<Entry>();
    entry->key = key;
    entry->hash = hash;
    entry->size = size;
    entry->texture = upload(image, entry->device_bytes);
    used_ += entry->device_bytes;
    return *entries_.emplace(key, std::move(entry))->second;
}

Texture TextureCache::upload(const Image& image, uint64_t& device_bytes) {
    device_bytes = 0;
    if (image.width == 0 || image.height == 0) return {};                     // the layer knows why, and said so
    const uint32_t pixel = bytes_per_pixel(image.format);
    auto side = [](uint32_t whole, uint32_t level) { return std::max(1u, level < 32 ? whole >> level : 0u); };
    uint64_t bytes = 0;
    for (uint32_t level = 0; level < image.levels; ++level) bytes += uint64_t(side(image.width, level)) * side(image.height, level) * pixel;
    if (image.pixels.size() < bytes || bytes == 0) {
        static bool said = false;
        if (!said) nue_log_write(NUE_LOG_WARN, "raster", nullptr, 0, "texture cache: an image of %u x %u, %u levels, came with %zu bytes instead of %llu; it is not shown", image.width, image.height, image.levels,
                                 image.pixels.size(), static_cast<unsigned long long>(bytes));
        said = true;
        return {};
    }
    const Texture texture = device_.create_texture({image.width, image.height, image.levels, image.format, false});
    if (!texture) return {};
    const uint8_t* from = image.pixels.data();
    for (uint32_t level = 0; level < image.levels; ++level) {
        const uint32_t row = side(image.width, level) * pixel;
        device_.update_texture(texture, level, {}, from, row);
        from += size_t(row) * side(image.height, level);
    }
    device_bytes = bytes;
    return texture;
}

void TextureCache::wrote(uint32_t address, uint32_t bytes) {
    if (bytes == 0) return;
    const uint64_t end = uint64_t(address) + bytes;
    for (auto i = places_.lower_bound(address > largest_ ? uint32_t(address - largest_) : 0u); i != places_.end() && i->first < end; ++i)
        if (uint64_t(i->first) + i->second.entry->size > address) i->second.written = true;
}

void TextureCache::end_frame() {
    if (used_ > budget_) {
        std::vector<std::multimap<uint64_t, std::unique_ptr<Entry>>::iterator> old;
        for (auto i = entries_.begin(); i != entries_.end(); ++i) if (i->second->device_bytes && frame_ - i->second->last_used >= keep_frames_) old.push_back(i);
        std::stable_sort(old.begin(), old.end(), [&](const auto& a, const auto& b) { return frame_ - a->second->last_used > frame_ - b->second->last_used; });
        for (auto i : old) {
            if (used_ <= budget_) break;
            Entry& entry = *i->second;
            for (auto place : entry.places) places_.erase(place);
            device_.destroy(entry.texture);
            used_ -= entry.device_bytes;
            entries_.erase(i);
        }
    }
    ++frame_;
}

void TextureCache::clear() {
    for (auto& [key, entry] : entries_) if (entry->texture) device_.destroy(entry->texture);
    places_.clear();
    entries_.clear();
    used_ = 0;
    largest_ = 0;
}

}  // namespace nue::legacy::raster
