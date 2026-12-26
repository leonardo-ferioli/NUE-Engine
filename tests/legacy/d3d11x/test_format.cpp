#include "common.hpp"

TEST_CASE(sizes_of_formats) {
    CHECK_EQ(format_info(Format::R32G32B32_FLOAT).bytes, 12u);
    CHECK_EQ(format_info(Format::R16G16B16A16_FLOAT).bytes, 8u);
    CHECK_EQ(format_info(Format::R11G11B10_FLOAT).bytes, 4u);
    CHECK_EQ(format_info(Format::R16_UINT).bytes, 2u);
    CHECK_EQ(format_info(Format::R8_UNORM).bytes, 1u);
    CHECK_EQ(format_info(Format::BC1_UNORM).bytes, 8u);
    CHECK_EQ(format_info(Format::BC7_UNORM_SRGB).block, 4u);
    CHECK(format_info(Format::D24_UNORM_S8_UINT).depth && format_info(Format::D24_UNORM_S8_UINT).stencil);
    CHECK(!format_info(Format::D16_UNORM).stencil);
    CHECK(format_info(Format::R32_TYPELESS).typeless && !format_info(Format::R32_FLOAT).typeless);
    CHECK_EQ(format_info(Format(500)).bytes, 0u);
}

TEST_CASE(subresources_follow_each_other) {
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = 20; d.height = 10; d.layers = 3; d.mips = 5; d.format = Format::BC1_UNORM;
    CHECK_EQ(subresource_count(d), 15u);
    size_t end = 0;
    for (uint32_t i = 0; i < 15; ++i) {
        const SubresourceLayout l = subresource_layout(d, i);
        CHECK_EQ(l.offset, end);
        end = l.offset + l.size;
    }
    const SubresourceLayout top = subresource_layout(d, 0), last = subresource_layout(d, 4);
    CHECK_EQ(top.row_pitch, 40u); CHECK_EQ(top.rows, 3u); CHECK_EQ(top.size, size_t(120));
    CHECK_EQ(last.width, 1u); CHECK_EQ(last.size, size_t(8));
    ResourceDesc v;
    v.kind = ResourceKind::Texture3D; v.width = v.height = v.depth = 8; v.mips = 2; v.format = Format::R8G8B8A8_UNORM;
    CHECK_EQ(subresource_layout(v, 0).size, size_t(2048)); CHECK_EQ(subresource_layout(v, 1).size, size_t(256));
    d.mips = v.mips = 0;                            // the full chain
    CHECK_EQ(mip_count(d), 5u); CHECK_EQ(subresource_count(d), 15u); CHECK_EQ(subresource_layout(d, 4).size, size_t(8)); CHECK_EQ(mip_count(v), 4u);
}

TEST_MAIN_BEGIN
RUN(sizes_of_formats);
RUN(subresources_follow_each_other);
TEST_MAIN_END
