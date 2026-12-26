// From the game's memory to the renderer.
#include "placed/placed.hpp"
#include <algorithm>
#include <cstring>

namespace nue::d3d11x {

static constexpr uint32_t kSmall = 65536;   // buffers up to this size are compared whole

void PlacedGpu::Impl::refresh(Placed& p) {
    if (p.desc.kind == ResourceKind::Buffer && p.desc.width <= kSmall) return refresh_small_buffer(p);
    const uint64_t now = generation.load(std::memory_order_acquire);
    if (p.seen == now) return;
    p.seen = now;
    refresh_samples(p);
}

void PlacedGpu::Impl::refresh_small_buffer(Placed& p) {
    if (!p.last.empty() && !std::memcmp(p.last.data(), p.memory, p.desc.width)) return;
    p.last.assign(p.memory, p.memory + p.desc.width);
    const Mapped m = gpu.map(p.id, 0, MapType::WriteDiscard, false);
    if (m.bytes.size() < p.desc.width) return;
    std::memcpy(m.bytes.data(), p.last.data(), p.desc.width);
    gpu.unmap(p.id, 0);
    ++stats.constant_uploads;
}

// 32 words spread over the bytes. Never 0, which means "not uploaded".
static uint64_t sample(const std::byte* p, uint64_t bytes) {
    uint64_t h = 0xcbf29ce484222325;
    const uint64_t words = bytes / 8, step = std::max<uint64_t>(1, words / 32);
    for (uint64_t i = 0; i < words; i += step) {
        uint64_t w;
        std::memcpy(&w, p + i * 8, 8);
        h = (h ^ w) * 0x9e3779b97f4a7c15;
        h ^= h >> 29;
    }
    return h | 1;
}

void PlacedGpu::Impl::refresh_samples(Placed& p) {
    ++stats.checks;
    if (p.desc.kind == ResourceKind::Buffer) {
        const uint64_t sum = sample(p.memory, p.desc.width);
        if (p.sums[0] == sum) return;
        p.sums[0] = sum;
        gpu.update(p.id, 0, nullptr, {{p.memory, p.desc.width}, 0, 0});
        ++stats.uploads; stats.uploaded_bytes += p.desc.width;
        return;
    }
    const bool volume = p.desc.kind == ResourceKind::Texture3D;
    for (uint32_t i = 0; i < p.sums.size(); ++i) {
        const tiling::Level& l = p.layout.planes[0].levels[i % p.desc.mips];
        const uint64_t bytes = l.slice_bytes * (volume ? l.slices : 1), sum = sample(p.memory + l.offset + l.slice_bytes * (volume ? 0 : i / p.desc.mips), bytes);
        if (p.sums[i] == sum) continue;
        p.sums[i] = sum;
        upload_texture(p, i);
    }
}

void PlacedGpu::Impl::upload_texture(Placed& p, uint32_t sub) {
    const uint32_t level = sub % p.desc.mips, layer = sub / p.desc.mips;
    const tiling::Level& l = p.layout.planes[0].levels[level];
    const uint32_t row = l.width * p.layout.planes[0].element_bytes, slice = row * l.height, slices = p.desc.kind == ResourceKind::Texture3D ? l.slices : 1;
    rows.resize(size_t(slice) * slices);
    for (uint32_t z = 0; z < slices; ++z) tiling::read_slice(p.layout, 0, level, layer + z, p.memory, rows.data() + size_t(slice) * z, row);
    gpu.update(p.id, sub, nullptr, {rows, row, slice});
    ++stats.uploads; stats.uploaded_bytes += rows.size();
}

}  // namespace nue::d3d11x
