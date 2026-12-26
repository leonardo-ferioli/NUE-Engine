// From the game's memory to the renderer.
#include "placed/placed.hpp"
#include <algorithm>
#include <array>
#include <cstring>

namespace nue::d3d11x {

void PlacedGpu::Impl::change(What what, uintptr_t from, uintptr_t to) {
    std::lock_guard lock(change_mutex);
    const uint64_t next = generation.load(std::memory_order_relaxed) + 1;
    switch (what) {
        case What::All: all_changed = next; break;
        case What::Buffers: buffers_changed = next; break;
        case What::Range: ranges[range_count++ % ranges.size()] = {next, from, to}; range_changed = next; break;
    }
    generation.store(next, std::memory_order_release);
}
PlacedGpu::Impl::Touch PlacedGpu::Impl::touched(const Placed& p) {
    const bool buffer = p.desc.kind == ResourceKind::Buffer;
    const uint64_t bytes = buffer ? p.desc.width : p.layout.size;
    const uintptr_t from = uintptr_t(p.memory), to = from + bytes;
    Touch t = all_changed > p.seen || (buffer && buffers_changed > p.seen) ? Touch::Perhaps : Touch::None;
    if (range_changed <= p.seen) return t;
    std::lock_guard lock(change_mutex);
    for (size_t i = 0; i < ranges.size(); ++i) {                        // the last one first
        if (i >= range_count) return t;
        const Range& r = ranges[(range_count - 1 - i) % ranges.size()];
        if (r.generation <= p.seen) return t;
        if (r.from >= to || from >= r.to) continue;
        if ((r.to - r.from) / 4 <= bytes) return Touch::Named;
        t = Touch::Perhaps;
    }
    return Touch::Perhaps;                                              // there were more than are remembered
}

void PlacedGpu::Impl::refresh(Placed& p, bool at_once) {
    if (p.small) return refresh_small_buffer(p);
    const uint64_t now = generation.load(std::memory_order_acquire);
    const Touch t = !p.seen ? Touch::Named : p.seen == now ? Touch::None : touched(p);
    p.seen = now;
    p.pending |= t != Touch::None;
    if (!p.pending) return;
    // Titles flush everything several times in a picture. A texture that has not changed in a while is looked at once in each, and later once in four: a change that
    // nothing but such a flush tells of may show that much later. present() has the stages look again.
    if (t != Touch::Named && !at_once && p.steady >= 8 && (p.picture == picture || (p.steady >= 40 && (picture ^ p.id.id) & 3))) return;
    p.pending = false;
    refresh_samples(p, t == Touch::Named);
}

void PlacedGpu::Impl::refresh_small_buffer(Placed& p, uint32_t from, uint32_t bytes) {
    from = std::min(from, p.desc.width);
    if (!p.last.empty() && !std::memcmp(p.last.data() + from, p.memory + from, std::min(bytes, p.desc.width - from))) return;
    p.last.assign(p.memory, p.memory + p.desc.width);
    const Mapped m = gpu.map(p.id, 0, MapType::WriteDiscard, false);
    if (m.bytes.size() < p.desc.width) return;
    std::memcpy(m.bytes.data(), p.last.data(), p.desc.width);
    gpu.unmap(p.id, 0);
    ++stats.constant_uploads;
}

// 32 words spread over the bytes, and 1024 when those are all 0. Never 0, which means "not uploaded".
static uint64_t sample(const std::byte* p, uint64_t bytes, bool* blank = nullptr) {
    uint64_t h = 0xcbf29ce484222325, all = 0;
    for (const uint64_t count : {32, 1024}) {
        const uint64_t words = bytes / 8, step = std::max<uint64_t>(1, words / count);
        for (uint64_t i = 0; i < words; i += step) {
            uint64_t w;
            std::memcpy(&w, p + i * 8, 8);
            all |= w;
            h = (h ^ w) * 0x9e3779b97f4a7c15;
            h ^= h >> 29;
        }
        if (all) break;
    }
    if (blank) *blank = !all;
    return h | 1;
}

void PlacedGpu::Impl::refresh_samples(Placed& p, bool all_of_it) {
    ++stats.checks;
    if (p.desc.kind == ResourceKind::Buffer) {
        holding(p.memory, p.desc.width, [&] {
            const uint64_t sum = sample(p.memory, p.desc.width);
            if (p.sums[0] == sum) return;
            p.sums[0] = sum;
            gpu.update(p.id, 0, nullptr, {{p.memory, p.desc.width}, 0, 0});
            ++stats.uploads; stats.uploaded_bytes += p.desc.width;
        });
        return;
    }
    const bool volume = p.desc.kind == ResourceKind::Texture3D;
    const auto place = [&](uint32_t i) {
        const tiling::Level& l = p.layout.planes[0].levels[i % p.desc.mips];
        return std::span<const std::byte>{p.memory + l.offset + l.slice_bytes * (volume ? 0 : i / p.desc.mips), size_t(l.slice_bytes * (volume ? l.slices : 1))};
    };
    // Nearly always all of it is there, and the same. Where nothing was found yet the samples do not say so: still_blank() goes on looking.
    bool same = false;
    const auto compare = [&] {
        same = true;
        for (uint32_t i = 0; i < p.sums.size() && same; ++i) { const auto b = place(i); same = !p.blank[i] && p.sums[i] == sample(b.data(), b.size()); }
    };
    p.picture = picture;
    if (!hold) compare(); else if (!hold(p.memory, p.layout.size, compare)) same = false;
    if (same) { ++p.steady; return; }
    const uint64_t before = stats.uploads;
    for (uint32_t i = 0; i < p.sums.size(); ++i) {
        const std::byte* const from = place(i).data();
        const uint64_t bytes = place(i).size();
        bool changed = false;
        holding(from, bytes, [&] {
            bool blank;
            const uint64_t sum = sample(from, bytes, &blank);
            if (p.sums[i] == sum && !p.blank[i]) return;
            if (blank) blank = still_blank(p, i, from, bytes, all_of_it);
            if (p.sums[i] == sum && blank) return;
            p.sums[i] = sum; p.blank[i] = blank; changed = true;
            untile(p, i);
        });
        if (changed) upload_texture(p, i);
    }
    p.steady = stats.uploads == before ? p.steady + 1 : 0;
    choose_level(p);
}

// The samples found nothing. All of it is read the first time, so that a level with a few texels in it is not taken for one that was not loaded; later, while nothing
// is found, a part of it at a time, unless the title says that it wrote there.
bool PlacedGpu::Impl::still_blank(Placed& p, uint32_t sub, const std::byte* memory, uint64_t bytes, bool all_of_it) {
    static constexpr uint64_t kLook = 65536;
    static const std::array<std::byte, 4096> zeros{};
    const bool all = all_of_it || !p.blank[sub];
    uint64_t at = all || p.looked[sub] >= bytes ? 0 : p.looked[sub];
    const uint64_t end = all ? bytes : std::min(bytes, at + kLook);
    for (; at < end; at += zeros.size()) if (std::memcmp(memory + at, zeros.data(), std::min<uint64_t>(zeros.size(), end - at))) { p.looked[sub] = 0; return false; }
    p.looked[sub] = all ? 0 : end;
    return true;
}

// Titles make a texture with all its levels, load the small ones first and the large ones when they are needed. What is not there reads as black in the renderer, so
// shaders get to see only what is. A level was not loaded when some layer has nothing in it and something in a coarser one; a layer that is empty everywhere says nothing.
void PlacedGpu::Impl::choose_level(Placed& p) {
    const uint32_t mips = p.desc.mips, layers = uint32_t(p.sums.size()) / mips;
    std::vector<uint8_t> used(layers);              // something in it, so far
    uint32_t first = 0;
    for (uint32_t level = mips; level-- > 0;) {
        bool there = true, loaded = true, any = false;
        for (uint32_t layer = 0; layer < layers; ++layer) {
            const uint32_t i = level + layer * mips;
            there &= p.sums[i] != 0;
            if (!p.blank[i]) used[layer] = any = true; else loaded &= !used[layer];
        }
        if (!there) break;
        if (loaded && any) first = level;
    }
    if (first != p.first_level) show_from(p, first);
}
void PlacedGpu::Impl::show_from(Placed& p, uint32_t level) {
    std::lock_guard lock(views_mutex);
    p.first_level = level;
    for (const auto& [id, d] : p.views) {
        gpu.destroy(ObjectKind::View, id.id);
        if (!make_view(p, id, d) && log) log("a view of a placed texture could not be made again from level " + std::to_string(level));
    }
}
bool PlacedGpu::Impl::make_view(const Placed& p, ViewId id, ViewDesc d) {
    const uint32_t skip = std::min(p.first_level > d.first_mip ? p.first_level - d.first_mip : 0, d.mips - 1);
    d.first_mip += skip; d.mips -= skip;
    return gpu.create_view(id, twin(p.id), d);
}

// One subresource without its tiles, in `rows`.
void PlacedGpu::Impl::untile(const Placed& p, uint32_t sub) {
    const uint32_t level = sub % p.desc.mips, layer = sub / p.desc.mips;
    const tiling::Level& l = p.layout.planes[0].levels[level];
    const uint32_t row = l.width * p.layout.planes[0].element_bytes, slice = row * l.height, slices = p.desc.kind == ResourceKind::Texture3D ? l.slices : 1;
    rows.resize(size_t(slice) * slices);
    for (uint32_t z = 0; z < slices; ++z) tiling::read_slice(p.layout, 0, level, layer + z, p.memory, rows.data() + size_t(slice) * z, row);
}
void PlacedGpu::Impl::upload_texture(Placed& p, uint32_t sub) {
    const tiling::Level& l = p.layout.planes[0].levels[sub % p.desc.mips];
    const uint32_t row = l.width * p.layout.planes[0].element_bytes;
    gpu.update(p.id, sub, nullptr, {rows, row, row * l.height});
    ++stats.uploads; stats.uploaded_bytes += rows.size();
}

}  // namespace nue::d3d11x
