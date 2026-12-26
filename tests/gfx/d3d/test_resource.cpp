// Item 8 of docs/NUE_BGFX.md: views with another format, mip or slice, copies, resolves, clears, updates, mapping and reading back.
#include "d3d_test.h"

#include <algorithm>
#include <numeric>

namespace {

const Vec4 kLeft = {-1, -1, 0, 1};

template <class T, class F> int differ(const std::vector<T>& px, uint32_t w, F f) {
    int wrong = 0;
    for (uint32_t i = 0; i < px.size(); ++i) wrong += !(px[i] == T(f(i % w, i / w)));
    return wrong;
}
d3d::View* sub_view(d3d::Texture* t, ViewKind::Enum kind, Dim::Enum dim, uint32_t mip, uint32_t mips, uint32_t layer, uint32_t layers, Format::Enum format = Format::Unknown) {
    d3d::ViewDesc vd;
    vd.kind = kind; vd.dim = dim; vd.mip = mip; vd.mips = mips; vd.layer = layer; vd.layers = layers; vd.format = format;
    return d3d::createView(t, vd);
}
std::vector<uint32_t> ramp(uint32_t n, uint32_t base = 0) { std::vector<uint32_t> v(n); std::iota(v.begin(), v.end(), base); return v; }

// Draws a texture with texelFetch into a new target of `format`.
template <class T> std::vector<T> show(d3d::View* v, uint32_t w, uint32_t h, Format::Enum format, IVec4 at = {0, 0, 0, 0}) {
    Scene s;
    const bool u = sizeof(T) == sizeof(UVec4) && format == Format::RGBA32Uint;
    const std::vector<d3d::Binding> table = {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1, 0, Dim::Tex2D, u ? Numeric::Uint : Numeric::Float)};
    Shader ps(u ? shader(Stage::Pixel, fetch_u_frag, sizeof(fetch_u_frag), table, "fetch_u") : shader(Stage::Pixel, fetch_frag, sizeof(fetch_frag), table, "fetch"));
    CHECK(ps && v);
    Texture out(target(format, w, h));
    View rt(view(out, ViewKind::Color));
    s.begin({rt}, nullptr, float(w), float(h));
    d3d::setShader(s.list, Stage::Pixel, ps);
    d3d::setTextures(s.list, Stage::Pixel, 0, 1, &v);
    constants(s.list, Stage::Pixel, 0, &at, sizeof(at));
    s.rect(kFull);
    CHECK(run(s.list));
    return read<T>(out);
}

}  // namespace

// One texture seen as sRGB, as plain numbers, as bits, with other channels.
TEST_CASE(views_with_other_formats) {
    const std::vector<uint32_t> texels(16, 0x40ff8000u);                            // r 0, g 0x80, b 0xff, a 0x40
    Texture t(texture_with(Format::RGBA8Unorm, 4, 4, texels.data(), TextureFlag::Sampled | TextureFlag::ColorTarget | TextureFlag::OtherFormats));
    View srgb(sub_view(t, ViewKind::Sampled, Dim::Tex2D, 0, 1, 0, 1, Format::RGBA8Srgb)), bits(sub_view(t, ViewKind::Sampled, Dim::Tex2D, 0, 1, 0, 1, Format::RGBA8Uint)),
        whole(sub_view(t, ViewKind::Sampled, Dim::Tex2D, 0, 1, 0, 1, Format::R32Uint)), out(sub_view(t, ViewKind::Color, Dim::Tex2D, 0, 1, 0, 1, Format::RGBA8Srgb));
    CHECK(srgb && bits && whole && out);
    const Vec4 a = show<Vec4>(srgb, 4, 4, Format::RGBA32Float)[0];
    CHECK_NEAR(a.y, 0.2159, 1e-3); CHECK_NEAR(a.w, 0.251, 1e-3);
    const UVec4 b = show<UVec4>(bits, 4, 4, Format::RGBA32Uint)[0];
    CHECK(b.x == 0 && b.y == 0x80 && b.z == 0xff && b.w == 0x40);
    CHECK_EQ(show<UVec4>(whole, 4, 4, Format::RGBA32Uint)[0].x, 0x40ff8000u);
    d3d::ViewDesc vd;
    vd.swizzle[0] = 2; vd.swizzle[1] = 0; vd.swizzle[2] = 4; vd.swizzle[3] = 5;
    View mixed(d3d::createView(t, vd));
    CHECK((show<Vec4>(mixed, 4, 4, Format::RGBA32Float)[3] == Vec4{1, 0, 0, 1}));
    // Writing through the sRGB view.
    List l(d3d::createCommandList());
    d3d::begin(l);
    const float half[4] = {0.2159f, 1, 0, 0.5f};
    d3d::clearColor(l, out, half);
    CHECK(run(l));
    const std::vector<uint32_t> px = read<uint32_t>(t);
    CHECK_NEAR(px[7] & 0xff, 0x80, 1); CHECK_EQ(px[7] >> 8 & 0xffff, 0x00ffu);
    // Without OtherFormats a view with a format that is not the sRGB twin is refused.
    Texture strict(target(Format::RGBA8Unorm, 4, 4));
    callback().quiet = true;
    View no(sub_view(strict, ViewKind::Sampled, Dim::Tex2D, 0, 1, 0, 1, Format::R32Uint));
    callback().quiet = false;
    CHECK(no == nullptr);
}

// Drawing into one mip of one layer, reading another in the same pass.
TEST_CASE(mips_and_layers) {
    Texture t(d3d::createTexture(desc2d(Format::RGBA8Unorm, 16, 16, TextureFlag::Sampled | TextureFlag::ColorTarget, 3, 4)));
    List l(d3d::createCommandList());
    d3d::begin(l);
    std::vector<View> views;
    for (uint32_t layer = 0; layer < 4; ++layer) for (uint32_t mip = 0; mip < 3; ++mip) {
        views.emplace_back(sub_view(t, ViewKind::Color, Dim::Tex2DArray, mip, 1, layer, 1));
        const float c[4] = {layer / 255.0f, mip / 255.0f, 0, 1};
        d3d::clearColor(l, views.back(), c);
    }
    CHECK(run(l));
    int wrong = 0;
    for (uint32_t layer = 0; layer < 4; ++layer) for (uint32_t mip = 0; mip < 3; ++mip) {
        const std::vector<uint32_t> px = read<uint32_t>(t, d3d::subresource(mip, layer, 3));
        CHECK_EQ(px.size(), size_t(16 >> mip) * (16 >> mip));
        wrong += differ(px, 16 >> mip, [&](uint32_t, uint32_t) { return 0xff000000u | mip << 8 | layer; });
    }
    CHECK_EQ(wrong, 0);
    // Mip 1 of layer 2 from mip 0 of the same layer, as every down-sampling chain does.
    Scene s;
    Shader fetch(SHADER(Pixel, fetch_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1)}));
    View from(sub_view(t, ViewKind::Sampled, Dim::Tex2D, 0, 1, 2, 1));
    s.begin({views[2 * 3 + 1]}, nullptr, 8, 8);
    d3d::setShader(s.list, Stage::Pixel, fetch);
    d3d::View* v = from;
    d3d::setTextures(s.list, Stage::Pixel, 0, 1, &v);
    const IVec4 at = {0, 0, 0, 0};
    constants(s.list, Stage::Pixel, 0, &at, sizeof(at));
    s.rect(kLeft);
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(t, d3d::subresource(1, 2, 3)), 8, [](uint32_t x, uint32_t) { return x < 4 ? 0xff000002u : 0xff000102u; }), 0);
    CHECK_EQ(read<uint32_t>(t, d3d::subresource(1, 1, 3))[0], 0xff000101u);
}

TEST_CASE(texture_3d) {
    d3d::TextureDesc td;
    td.dim = Dim::Tex3D; td.format = Format::R32Uint; td.width = 4; td.height = 4; td.depth = 4; td.flags = TextureFlag::Sampled | TextureFlag::ColorTarget | TextureFlag::Storage;
    const std::vector<uint32_t> data = ramp(64);
    const d3d::SubresourceData sd = {data.data(), 16, 64};
    td.data = &sd;
    Texture t(d3d::createTexture(td)), u(d3d::createTexture(td));
    View slice(sub_view(t, ViewKind::Color, Dim::Tex3D, 0, 1, 2, 1));
    CHECK(t && u && slice);
    List l(d3d::createCommandList());
    d3d::begin(l);
    Scene s;
    Shader cu(SHADER(Pixel, color_u_frag, {bind(BindingType::ConstantBuffer, 0, 0)}));
    s.begin({slice}, nullptr, 4, 4);
    d3d::setShader(s.list, Stage::Pixel, cu);
    const UVec4 seven = {777, 0, 0, 0};
    constants(s.list, Stage::Pixel, 0, &seven, sizeof(seven));
    s.rect(kLeft);
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(t), 4, [&](uint32_t x, uint32_t y) { return y / 4 == 2 && x < 2 ? 777u : y * 4 + x; }), 0);
    const d3d::Box box = {1, 1, 0, 3, 3, 2};
    d3d::copyTexture(l, u, 0, 0, 0, 2, t, 0, &box);
    const std::vector<uint32_t> patch = ramp(8, 1000);
    const d3d::Box corner = {2, 2, 0, 4, 4, 2};
    d3d::updateTexture(l, u, 0, &corner, patch.data(), 8, 16);
    CHECK(run(l));
    const std::vector<uint32_t> px = read<uint32_t>(u);
    int wrong = 0;
    for (uint32_t z = 0; z < 4; ++z) for (uint32_t y = 0; y < 4; ++y) for (uint32_t x = 0; x < 4; ++x) {
        uint32_t want = z * 16 + y * 4 + x;
        if (z >= 2 && x < 2 && y < 2) want = (z - 2) * 16 + (y + 1) * 4 + x + 1;
        if (z < 2 && x >= 2 && y >= 2) want = 1000 + z * 4 + (y - 2) * 2 + x - 2;
        wrong += px[z * 16 + y * 4 + x] != want;
    }
    CHECK_EQ(wrong, 0);
}

TEST_CASE(region_copies) {
    const std::vector<uint32_t> a = ramp(64), b = ramp(64, 1000);
    Texture src(texture_with(Format::R32Uint, 8, 8, a.data())), dst(texture_with(Format::R32Uint, 8, 8, b.data())), rgba(texture_with(Format::RGBA8Unorm, 8, 8, b.data()));
    Buffer pack(buffer(4096, 0));
    List l(d3d::createCommandList());
    d3d::begin(l);
    const d3d::Box box = {2, 1, 0, 5, 4, 1};
    d3d::copyTexture(l, dst, 0, 4, 5, 0, src, 0, &box);
    d3d::copyTexture(l, dst, 0, 0, 0, 0, src, 0, &box);                             // twice into the same texture, one after the other
    d3d::copyResource(l, rgba, dst);                                                // another format of the same size
    d3d::copyTextureToBuffer(l, pack, 16, 64, 0, rgba, 0, &box);                    // with a pitch of its own
    const d3d::Box row = {0, 7, 0, 3, 8, 1};
    d3d::copyBufferToTexture(l, dst, 0, &row, pack, 16 + 64, 64, 0);
    // A copy inside one texture, between places that do not meet.
    const d3d::Box one = {4, 5, 0, 5, 6, 1};
    d3d::copyTexture(l, dst, 0, 7, 0, 0, dst, 0, &one);
    CHECK(run(l));
    auto after = [&](uint32_t x, uint32_t y) {
        if (x < 3 && y < 3) return (y + 1) * 8 + x + 2;
        if (x >= 4 && x < 7 && y >= 5) return (y - 4) * 8 + x - 2;
        return 1000 + y * 8 + x;
    };
    CHECK_EQ(differ(read<uint32_t>(rgba), 8, after), 0);
    CHECK_EQ(differ(read<uint32_t>(dst), 8, [&](uint32_t x, uint32_t y) { return y == 7 && x < 3 ? after(x + 2, 2) : x == 7 && y == 0 ? after(4, 5) : after(x, y); }), 0);
}

// Blocks: updates and copies of parts, and a block from a texel of its size.
TEST_CASE(compressed) {
    if (!d3d::isFormatSupported(Format::BC1Unorm, d3d::FormatUse::Sampled)) { std::printf("  no BC formats: skipped\n"); return; }
    auto block = [](uint16_t rgb565) { return uint64_t(rgb565) | uint64_t(rgb565) << 16; };       // all 16 texels the first colour
    const uint64_t red = block(0xf800), green = block(0x07e0), blue = block(0x001f);
    const uint64_t blocks[4] = {red, red, red, red}, mip1 = blue, mip2 = green;
    d3d::TextureDesc td = desc2d(Format::BC1Unorm, 8, 8, TextureFlag::Sampled, 0);
    const d3d::SubresourceData sd[4] = {{blocks, 16, 0}, {&mip1, 8, 0}, {&mip2, 8, 0}, {&mip2, 8, 0}};
    td.data = sd;
    Texture t(d3d::createTexture(td)), texel(texture_with(Format::RG32Uint, 1, 1, &blue));
    CHECK(t && texel);
    List l(d3d::createCommandList());
    d3d::begin(l);
    const d3d::Box right = {4, 0, 0, 8, 4, 1};
    d3d::updateTexture(l, t, 0, &right, &green, 8, 0);
    d3d::copyTexture(l, t, 0, 0, 4, 0, texel, 0);                                   // 1x1 of 8 bytes is one block
    CHECK(run(l));
    CHECK((read<uint64_t>(t) == std::vector<uint64_t>{red, green, blue, red}));
    CHECK((read<uint64_t>(t, 2) == std::vector<uint64_t>{green}));                  // 2x2 texels are still one block
    View v(view(t, ViewKind::Sampled));
    const std::vector<Vec4> px = show<Vec4>(v, 8, 8, Format::RGBA32Float);
    CHECK((px[0] == Vec4{1, 0, 0, 1} && px[7] == Vec4{0, 1, 0, 1} && px[8 * 7] == Vec4{0, 0, 1, 1} && px[63] == Vec4{1, 0, 0, 1}));
    CHECK((show<Vec4>(v, 2, 2, Format::RGBA32Float, {0, 0, 1, 0})[0] == Vec4{0, 0, 1, 1}));
}

// Depth to colour, colour to depth, by copy.
TEST_CASE(depth_copies) {
    std::vector<float> z(64);
    for (int i = 0; i < 64; ++i) z[i] = float(i) / 64;
    Texture color(texture_with(Format::R32Float, 8, 8, z.data())), depth(target(Format::D32, 8, 8)), back(d3d::createTexture(desc2d(Format::R32Float, 8, 8)));
    List l(d3d::createCommandList());
    d3d::begin(l);
    d3d::copyResource(l, depth, color);
    d3d::copyResource(l, back, depth);
    CHECK(run(l));
    CHECK(read<float>(depth) == z);
    CHECK(read<float>(back) == z);
    // Stencil apart from depth, and seen by a shader.
    Texture ds(target(Format::D32S8, 8, 8));
    std::vector<uint8_t> st(8 * 256);
    for (uint32_t y = 0; y < 8; ++y) for (uint32_t x = 0; x < 8; ++x) st[y * 256 + x] = uint8_t(y * 16 + x);
    Buffer up(buffer(uint32_t(st.size()), 0, st.data(), d3d::Memory::Upload));
    d3d::begin(l);
    View dv(view(ds, ViewKind::Depth));
    d3d::clearDepth(l, dv, d3d::ClearFlag::Depth | d3d::ClearFlag::Stencil, 0.5f, 1);
    d3d::copyBufferToTexture(l, ds, 0, nullptr, up, 0, 256, 0, d3d::ClearFlag::Stencil);
    CHECK(run(l));
    CHECK_EQ(differ(read<uint8_t>(ds, 0, d3d::ClearFlag::Stencil), 8, [](uint32_t x, uint32_t y) { return y * 16 + x; }), 0);
    CHECK_EQ(differ(read<float>(ds, 0, d3d::ClearFlag::Depth), 8, [](uint32_t, uint32_t) { return 0.5f; }), 0);
    d3d::ViewDesc vd;
    vd.stencil = true;
    View sv(d3d::createView(ds, vd)), zv(view(ds, ViewKind::Sampled));
    CHECK_EQ(show<UVec4>(sv, 8, 8, Format::RGBA32Uint)[8 * 3 + 5].x, 3u * 16 + 5);
    CHECK_EQ(show<Vec4>(zv, 8, 8, Format::RGBA32Float)[9].x, 0.5f);
}

TEST_CASE(resolves) {
    if (!(d3d::getCaps().colorSampleCounts & 4)) { std::printf("  no 4 samples: skipped\n"); return; }
    Scene s;
    d3d::TextureDesc td = desc2d(Format::RGBA8Unorm, 8, 8, TextureFlag::Sampled | TextureFlag::ColorTarget | TextureFlag::OtherFormats, 1, 2, 4);
    Texture ms(d3d::createTexture(td));
    td.samples = 1;
    Texture plain(d3d::createTexture(td)), srgb(d3d::createTexture(td));
    View mv(sub_view(ms, ViewKind::Color, Dim::Tex2DMSArray, 0, 1, 1, 1));
    CHECK(ms && plain && srgb && mv);
    s.begin({mv}, nullptr, 8, 8);
    const float black[4] = {0, 0, 0, 1};
    d3d::clearColor(s.list, mv, black);
    d3d::setBlendState(s.list, nullptr, nullptr, 0x3);                              // half of the samples
    s.rect(kLeft, {1, 1, 1, 1});
    const float grey[4] = {0.25f, 0.25f, 0.25f, 1};
    View p0(sub_view(plain, ViewKind::Color, Dim::Tex2DArray, 0, 1, 0, 1)), s0(sub_view(srgb, ViewKind::Color, Dim::Tex2DArray, 0, 1, 0, 1));
    d3d::clearColor(s.list, p0, grey);
    d3d::clearColor(s.list, s0, grey);
    d3d::resolve(s.list, plain, 1, ms, 1);                                          // layer 1 into layer 1
    d3d::resolve(s.list, srgb, 1, ms, 1, Format::RGBA8Srgb);
    CHECK(run(s.list));
    const std::vector<uint32_t> a = read<uint32_t>(plain, 1), b = read<uint32_t>(srgb, 1);
    CHECK_NEAR(a[0] & 0xff, 127.5, 1); CHECK_EQ(a[7], 0xff000000u);
    // As light (188), or of the stored numbers (128): Vulkan leaves it to the driver, and AMD's on Windows does the latter.
    CHECK((b[0] & 0xff) >= 187 && (b[0] & 0xff) <= 189 || (b[0] & 0xff) >= 127 && (b[0] & 0xff) <= 128); CHECK_EQ(b[7], 0xff000000u);
    CHECK_EQ(read<uint32_t>(plain, 0)[0] & 0xff, 0x40u);                            // the other layer was left alone
}

TEST_CASE(storage_clears) {
    Texture t(d3d::createTexture(desc2d(Format::RGBA8Unorm, 8, 8, TextureFlag::Sampled | TextureFlag::Storage, 2, 2))), f(d3d::createTexture(desc2d(Format::RGBA16Float, 4, 4, TextureFlag::Sampled | TextureFlag::Storage)));
    Buffer raw(buffer_of(ramp(64), BufferUse::Storage)), typed(buffer_of(ramp(64), BufferUse::StorageTexel));
    View tv(sub_view(t, ViewKind::Storage, Dim::Tex2DArray, 1, 1, 0, d3d::kAll)), fv(view(f, ViewKind::Storage)), rv(view(raw, ViewKind::Storage, Format::Unknown, 0, 128)), bv(view(typed, ViewKind::Storage, Format::RG16Float));
    CHECK(tv && fv && rv && bv);
    List l(d3d::createCommandList());
    d3d::begin(l);
    const uint32_t bits[4] = {1, 2, 0xffffff03u, 4};                                // the low bits of each component count
    d3d::clearStorageUint(l, tv, bits);
    const float half[4] = {0.5f, -2, 1024, 1};
    d3d::clearStorageFloat(l, fv, half);
    const uint32_t v[4] = {0xabcd1234u, 9, 9, 9};
    d3d::clearStorageUint(l, rv, v);
    d3d::clearStorageFloat(l, bv, half);
    CHECK(run(l));
    for (uint32_t layer = 0; layer < 2; ++layer) CHECK_EQ(differ(read<uint32_t>(t, d3d::subresource(1, layer, 2)), 4, [](uint32_t, uint32_t) { return 0x04030201u; }), 0);
    const std::vector<uint16_t> h = read<uint16_t>(f);
    CHECK(h[0] == 0x3800 && h[1] == 0xc000 && h[2] == 0x6400 && h[3] == 0x3c00);
    CHECK_EQ(differ(read<uint32_t>(raw), 64, [](uint32_t x, uint32_t) { return x < 32 ? 0xabcd1234u : x; }), 0);
    CHECK_EQ(differ(read<uint32_t>(typed), 64, [](uint32_t, uint32_t) { return 0xc0003800u; }), 0);
}

// Updates between draws: each draw sees what was there when it was recorded.
TEST_CASE(updates_between_draws) {
    Scene s;
    Shader fetch(SHADER(Pixel, fetch_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1)}));
    const std::vector<float> start(16, 1);
    Texture t(texture_with(Format::R32Float, 4, 4, start.data())), out(target(Format::R32Float, 8, 4));
    View tv(view(t, ViewKind::Sampled)), ov(view(out, ViewKind::Color));
    Buffer cb(buffer(256, BufferUse::Constant)), up(buffer(256, BufferUse::Constant, nullptr, d3d::Memory::Upload));
    s.begin({ov}, nullptr, 8, 4);
    d3d::View* v = tv;
    d3d::setTextures(s.list, Stage::Pixel, 0, 1, &v);
    d3d::setShader(s.list, Stage::Pixel, fetch);
    IVec4 at = {0, 0, 0, 0};
    d3d::setConstantBuffer(s.list, Stage::Pixel, 0, cb);
    d3d::updateBuffer(s.list, cb, 0, sizeof(at), &at);
    s.rect({-1, -1, -0.5f, 1});                                                     // columns 0, 1: the start
    const float two[4] = {2, 3, 2, 3};
    const d3d::Box box = {0, 0, 0, 2, 2, 1};
    d3d::updateTexture(s.list, t, 0, &box, two, 8, 0);
    at.x = -2;
    d3d::updateBuffer(s.list, cb, 0, sizeof(at), &at);
    s.rect({-0.5f, -1, 0, 1});                                                      // columns 2, 3: the update in the upper half
    // Write discard: the draws before keep the old memory.
    d3d::setConstantBuffer(s.list, Stage::Pixel, 0, up);
    at.x = -4;
    std::memcpy(d3d::mapDiscard(s.list, up), &at, sizeof(at));
    s.rect({0, -1, 0.5f, 1});
    at.x = -5;                                                                      // one texel further
    std::memcpy(d3d::mapDiscard(s.list, up), &at, sizeof(at));
    s.rect({0.5f, -1, 1, 1});                                                       // columns 6, 7: texels 1, 2
    CHECK(run(s.list));
    CHECK_EQ(differ(read<float>(out), 8, [](uint32_t x, uint32_t y) { return x < 2 || y >= 2 ? 1.0f : x == 2 || x == 4 ? 2.0f : x == 3 || x == 5 || x == 6 ? 3.0f : 1.0f; }), 0);
    // After the submit getPointer is the newest memory, and another list reads it.
    CHECK_EQ(static_cast<const IVec4*>(d3d::getPointer(up))->x, -5);
    Buffer copy(buffer(16, 0, nullptr, d3d::Memory::Readback));
    List l(d3d::createCommandList());
    d3d::begin(l);
    d3d::copyBuffer(l, copy, 0, up, 0, 16);
    CHECK(run(l));
    CHECK_EQ(static_cast<const IVec4*>(d3d::getPointer(copy))->x, -5);
}

TEST_CASE(buffer_copies) {
    Buffer a(buffer_of(ramp(64), 0)), b(buffer_of(ramp(64, 100), 0));
    List l(d3d::createCommandList());
    d3d::begin(l);
    d3d::copyBuffer(l, b, 16, a, 0, 32);
    d3d::copyBuffer(l, a, 128, b, 16, 32);                                          // reads what the copy before wrote
    d3d::copyBuffer(l, a, 0, a, 128, 16);                                           // inside one buffer
    const uint32_t v[2] = {7, 8};
    d3d::updateBuffer(l, a, 252, 4, v);
    std::vector<uint32_t> large(50000, 5);                                          // more than vkCmdUpdateBuffer takes
    Buffer c(buffer(200000, 0));
    d3d::updateBuffer(l, c, 0, 200000, large.data());
    CHECK(run(l));
    CHECK_EQ(differ(read<uint32_t>(a), 64, [](uint32_t x, uint32_t) { return x < 4 ? x : x >= 32 && x < 40 ? x - 32 : x == 63 ? 7 : x; }), 0);
    CHECK_EQ(differ(read<uint32_t>(b), 64, [](uint32_t x, uint32_t) { return x >= 4 && x < 12 ? x - 4 : 100 + x; }), 0);
    CHECK(read<uint32_t>(c) == large);
}

TEST_CASE(generate_mips) {
    d3d::TextureDesc td = desc2d(Format::RGBA8Unorm, 16, 8, TextureFlag::Sampled | TextureFlag::ColorTarget, 0, 2);
    Texture t(d3d::createTexture(td));
    d3d::getDesc(t, &td);
    CHECK_EQ(td.mips, 5u);
    std::vector<uint32_t> checks(16 * 8);
    for (uint32_t i = 0; i < checks.size(); ++i) checks[i] = (i % 16 + i / 16) % 2 ? 0xffffffffu : 0xff000000u;
    List l(d3d::createCommandList());
    d3d::begin(l);
    d3d::updateTexture(l, t, d3d::subresource(0, 0, 5), nullptr, checks.data(), 64, 0);
    d3d::updateTexture(l, t, d3d::subresource(0, 1, 5), nullptr, std::vector<uint32_t>(128, 0xff0000ffu).data(), 64, 0);
    View all(view(t, ViewKind::Sampled, Dim::Tex2DArray));
    d3d::generateMips(l, all);
    CHECK(run(l));
    for (uint32_t mip = 1; mip < 5; ++mip) {
        const std::vector<uint32_t> a = read<uint32_t>(t, d3d::subresource(mip, 0, 5)), b = read<uint32_t>(t, d3d::subresource(mip, 1, 5));
        CHECK_EQ(a.size(), size_t(16 >> mip) * std::max(1, 8 >> mip));
        int wrong = 0;
        for (uint32_t p : a) wrong += (p & 0xff) < 126 || (p & 0xff) > 129;
        for (uint32_t p : b) wrong += p != 0xff0000ffu;
        CHECK_EQ(wrong, 0);
    }
}

// A target that is cleared, or given up, and then used partly.
TEST_CASE(clears_and_discard) {
    Scene s;
    Texture t(target(Format::RGBA8Unorm, 8, 8)), big(target(Format::RGBA8Unorm, 16, 16));
    View v(view(t, ViewKind::Color)), bv(view(big, ViewKind::Color));
    s.begin({v}, nullptr, 8, 8);
    const float red[4] = {1, 0, 0, 1}, green[4] = {0, 1, 0, 1};
    d3d::discard(s.list, v);
    d3d::clearColor(s.list, v, red);
    d3d::clearColor(s.list, v, green);                                              // the last one counts
    d3d::clearColor(s.list, bv, red);                                               // bound to nothing
    s.rect(kLeft, {0, 0, 1, 1});
    d3d::View* two[2] = {v, bv};
    d3d::setTargets(s.list, 2, two, nullptr);                                       // targets of two sizes: the smaller one counts
    d3d::clearColor(s.list, bv, green);
    s.rect({0, 0, 1, 1}, {1, 1, 1, 1});
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(t), 8, [](uint32_t x, uint32_t y) { return x < 4 ? 0xffff0000u : y < 4 ? 0xffffffffu : 0xff00ff00u; }), 0);
    const bool kept = d3d::getCaps().features & Feature::IndependentBlend;           // the shader has one output: without it what the draw covers in the other target is not defined
    const std::vector<uint32_t> px = read<uint32_t>(big);
    int wrong = 0;
    for (uint32_t i = 0; i < 256; ++i) wrong += px[i] != 0xff00ff00u && (kept || i % 16 >= 8 || i / 16 >= 8);
    CHECK_EQ(wrong, 0);
}

static void cases() {
    RUN(views_with_other_formats);
    RUN(mips_and_layers);
    RUN(texture_3d);
    RUN(region_copies);
    RUN(compressed);
    RUN(depth_copies);
    RUN(resolves);
    RUN(storage_clears);
    RUN(updates_between_draws);
    RUN(buffer_copies);
    RUN(generate_mips);
    RUN(clears_and_discard);
}
D3D_TEST_MAIN(cases)
