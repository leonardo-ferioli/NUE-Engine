// Console texture layouts. The last case also reads real textures from the file named by NUE_D3D11X_TEXTURE_PACK (made from the user's own copy of a game, never in
// the repository): repeated { u32 width, height, slices, mips, mode, format, volume, bytes } + data. Without it the case checks nothing.
#include "common.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace nue::d3d11x;

static ResourceDesc texture(uint32_t w, uint32_t h, Format f, uint32_t mips = 1, uint32_t layers = 1, uint32_t bind = BindShaderResource) {
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = w; d.height = h; d.format = f; d.mips = mips; d.layers = layers; d.bind = bind;
    return d;
}

TEST_CASE(sizes_follow_the_console) {
    tiling::Layout l;
    CHECK(tiling::compute(texture(1024, 1024, Format::BC1_UNORM, 11), tiling::Thin2D, l));
    CHECK_EQ(l.alignment, 16384u); CHECK_EQ(l.plane_count, 1u); CHECK_EQ(l.levels, 11u);
    CHECK_EQ(l.planes[0].levels[0].pitch, 256u); CHECK_EQ(l.planes[0].levels[1].offset, uint64_t(1024 * 1024 / 2));
    CHECK_EQ(l.planes[0].levels[2].mode, uint32_t(tiling::Thin2D)); CHECK_EQ(l.planes[0].levels[3].mode, uint32_t(tiling::Thin1D));   // 32 blocks are less than a macro tile
    CHECK(tiling::compute(texture(1920, 1080, Format::R8G8B8A8_UNORM), tiling::Thin2D, l));
    CHECK_EQ(l.planes[0].levels[0].pitch, 1920u); CHECK_EQ(l.planes[0].levels[0].rows, 1088u); CHECK_EQ(l.size, uint64_t(1920 * 1088 * 4));
    CHECK(!tiling::compute(texture(64, 64, Format::R8G8B8A8_UNORM), 16, l));
    CHECK(!tiling::compute(texture(64, 64, Format(500)), tiling::Thin2D, l));
    CHECK(tiling::compute(texture(1024, 1024, Format::R32_TYPELESS, 1, 1, BindDepthStencil | BindShaderResource), tiling::Depth2D0, l));
    CHECK_EQ(l.plane_count, 2u);
    CHECK(l.planes[0].kind == tiling::PlaneKind::Depth && l.planes[0].size == 4u << 20 && l.planes[1].kind == tiling::PlaneKind::HTile && l.planes[1].offset >= l.planes[0].size);
    CHECK_EQ(tiling::best_mode(texture(256, 256, Format::R8G8B8A8_UNORM)), uint32_t(tiling::Thin2D));
    CHECK_EQ(tiling::best_mode(texture(8, 8, Format::R8G8B8A8_UNORM)), uint32_t(tiling::Thin1D));
}

// Every element has a place of its own inside its slice, the copies agree with element_offset, and writing undoes reading.
TEST_CASE(tiles_are_a_permutation) {
    const Format formats[] = {Format::R8_UNORM, Format::R16_UNORM, Format::R8G8B8A8_UNORM, Format::R16G16B16A16_FLOAT, Format::R32G32B32A32_FLOAT, Format::BC1_UNORM};
    for (const Format f : formats) for (const uint32_t mode : {uint32_t(tiling::Thin2D), uint32_t(tiling::Thin1D), uint32_t(tiling::Display2D), uint32_t(tiling::LinearAligned)}) {
        const ResourceDesc d = texture(300, 140, f, 3, 3);
        const FormatInfo info = format_info(f);
        tiling::Layout l;
        CHECK(tiling::compute(d, mode, l));
        std::vector<std::byte> memory(l.size), back(l.size);
        uint32_t wrong = 0;
        for (uint32_t level = 0; level < 3; ++level) for (uint32_t slice = 0; slice < 3; ++slice) {
            const tiling::Level& v = l.planes[0].levels[level];
            const uint32_t row = v.width * info.bytes;
            std::vector<std::byte> rows(size_t(row) * v.height), again(rows.size());
            for (size_t i = 0; i < rows.size(); ++i) rows[i] = std::byte((i * 2654435761u + level * 7 + slice) >> 13);
            tiling::write_slice(l, 0, level, slice, memory.data(), rows.data(), row);
            tiling::read_slice(l, 0, level, slice, memory.data(), again.data(), row);
            wrong += again != rows;
            std::set<uint64_t> places;
            for (uint32_t y = 0; y < v.height; ++y) for (uint32_t x = 0; x < v.width; ++x) {
                const uint64_t at = tiling::element_offset(l, 0, level, x, y, slice);
                places.insert(at);
                wrong += at < v.offset + v.slice_bytes * slice || at + info.bytes > v.offset + v.slice_bytes * (slice + 1) || std::memcmp(&memory[at], &rows[size_t(y) * row + x * info.bytes], info.bytes);
            }
            wrong += places.size() != size_t(v.width) * v.height;
        }
        CHECK_EQ(wrong, 0u);
    }
}

// Real pictures: the sizes agree, and neighbours across the edges of tiles are as alike as neighbours inside them.
TEST_CASE(textures_of_a_game) {
    const char* path = std::getenv("NUE_D3D11X_TEXTURE_PACK");
    if (!path) return;
    std::FILE* f = std::fopen(path, "rb");
    CHECK(f != nullptr);
    if (!f) return;
    uint32_t h[8], textures = 0, sizes = 0;
    std::map<uint32_t, std::array<double, 4>> sums;   // element size -> inside, count, across, count
    while (std::fread(h, 4, 8, f) == 8) {
        std::vector<std::byte> data(h[7]);
        if (std::fread(data.data(), 1, data.size(), f) != data.size()) break;
        ResourceDesc d = texture(h[0], h[1], Format(h[5]), h[3], h[6] ? 1 : h[2]);
        if (h[6]) { d.kind = ResourceKind::Texture3D; d.depth = h[2]; }
        ++textures;
        tiling::Layout l;
        if (!tiling::compute(d, h[4], l) || l.size != data.size()) { ++sizes; continue; }
        const tiling::Level& v = l.planes[0].levels[0];
        if (v.mode != tiling::Thin2D || h[2] != 1) continue;
        const uint32_t e = l.planes[0].element_bytes, row = v.width * e;
        std::vector<std::byte> rows(size_t(row) * v.height);
        tiling::read_slice(l, 0, 0, 0, data.data(), rows.data(), row);
        std::array<double, 4>& s = sums[e];
        const auto at = [&](uint32_t x, uint32_t y) { return int(rows[size_t(y) * row + x * e + (e > 1)]); };
        for (uint32_t y = 0; y + 1 < v.height; ++y) for (uint32_t x = 0; x + 1 < v.width; ++x) {
            const int dx = std::abs(at(x, y) - at(x + 1, y)), dy = std::abs(at(x, y) - at(x, y + 1));
            if (x % 64 == 63) { s[2] += dx; ++s[3]; } else if (x % 8 != 7) { s[0] += dx; ++s[1]; }
            if (y % 32 == 31) { s[2] += dy; ++s[3]; } else if (y % 8 != 7) { s[0] += dy; ++s[1]; }
        }
    }
    std::fclose(f);
    std::printf("%u textures, %u with another size\n", textures, sizes);
    CHECK_EQ(sizes, 0u); CHECK(textures > 0);
    for (const auto& [e, s] : sums) {
        const double ratio = s[2] / s[3] / (s[0] / s[1]);
        std::printf("elements of %u bytes: difference across tiles / inside tiles = %.3f\n", e, ratio);
        CHECK(ratio < 1.15);
    }
}

TEST_MAIN_BEGIN
RUN(sizes_follow_the_console);
RUN(tiles_are_a_permutation);
RUN(textures_of_a_game);
TEST_MAIN_END
