// Item 7 of docs/NUE_BGFX.md: targets, blending, depth and stencil, rasterizer, viewports, samplers.
#include "d3d_test.h"

namespace {

using d3d::Blend;
using d3d::Compare;
using d3d::StencilOp;

using Blends = Own<d3d::BlendState>;
using Rasters = Own<d3d::RasterState>;
using Depths = Own<d3d::DepthState>;

const Vec4 kLeft = {-1, -1, 0, 1}, kRight = {0, -1, 1, 1}, kTop = {-1, 0, 1, 1};
const Vec4 kRed = {1, 0, 0, 1}, kGreen = {0, 1, 0, 1}, kBlue = {0, 0, 1, 1}, kWhite = {1, 1, 1, 1};
constexpr uint32_t R = 0xff0000ffu, G = 0xff00ff00u, B = 0xffff0000u, W = 0xffffffffu, K = 0xff000000u;

bool near4(const Vec4& a, const Vec4& b, float e) { return std::fabs(a.x - b.x) <= e && std::fabs(a.y - b.y) <= e && std::fabs(a.z - b.z) <= e && std::fabs(a.w - b.w) <= e; }

// How many of the pixels of a w-wide picture are not `f(x, y)`.
template <class T, class F> int differ(const std::vector<T>& px, uint32_t w, F f) {
    int wrong = 0;
    for (uint32_t i = 0; i < px.size(); ++i) wrong += !(px[i] == T(f(i % w, i / w)));
    return wrong;
}

}  // namespace

// Eight targets of eight formats, each with its own mask and blend.
TEST_CASE(eight_targets) {
    if (d3d::getCaps().maxColorTargets < 8) { std::printf("  only %u targets: skipped\n", d3d::getCaps().maxColorTargets); return; }
    Shader ps(SHADER(Pixel, colors8_frag, {bind(BindingType::ConstantBuffer, 0, 0)}));
    const bool independent = d3d::getCaps().features & Feature::IndependentBlend;
    Scene s;
    std::vector<Texture> t;
    std::vector<View> v;
    const Format::Enum formats[8] = {Format::RGBA32Float, Format::RGBA16Float, Format::RGBA32Float, Format::RGBA32Float, Format::R32Float, Format::RGBA32Float, Format::RG32Float, Format::RGBA16Float};
    for (Format::Enum f : formats) { t.emplace_back(target(f, 4, 4)); v.emplace_back(view(t.back(), ViewKind::Color)); }
    d3d::BlendDesc bd;
    bd.independent = true;
    bd.target[1].writeMask = 0x5;
    bd.target[2].enable = true; bd.target[2].src = Blend::SrcAlpha; bd.target[2].dst = Blend::InvSrcAlpha; bd.target[2].srcAlpha = Blend::Zero; bd.target[2].dstAlpha = Blend::One;
    bd.target[3].writeMask = 0;
    bd.target[5].enable = true; bd.target[5].src = Blend::Factor; bd.target[5].dst = Blend::One; bd.target[5].op = d3d::BlendOp::RevSubtract; bd.target[5].srcAlpha = Blend::One;
    bd.target[7].enable = true; bd.target[7].op = d3d::BlendOp::Max; bd.target[7].opAlpha = d3d::BlendOp::Min; bd.target[7].dst = Blend::One; bd.target[7].dstAlpha = Blend::One;
    if (!independent) bd = d3d::BlendDesc();
    Blends blend(d3d::createBlendState(bd));
    s.begin({v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]}, nullptr, 4, 4);
    const float clear[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    for (View& x : v) d3d::clearColor(s.list, x, clear);
    d3d::setShader(s.list, Stage::Pixel, ps);
    const float factor[4] = {0.25f, 0.5f, 0.75f, 1};
    d3d::setBlendState(s.list, blend, factor);
    Vec4 c[8];
    for (int i = 0; i < 8; ++i) c[i] = {float(i), 0.25f, 1, 0.25f};
    constants(s.list, Stage::Pixel, 0, c, sizeof(c));
    s.rect(kFull);
    d3d::copyBuffer(s.list, nullptr, 0, nullptr, 0, 0);                             // nothing with nothing: ignored
    CHECK(run(s.list));
    CHECK((read<Vec4>(t[0])[5] == c[0]));
    if (independent) {
        const std::vector<uint16_t> half = read<uint16_t>(t[1]);
        CHECK(half[0] == 0x3c00 && half[1] == 0x3800 && half[2] == 0x3c00 && half[3] == 0x3800);
        CHECK(near4(read<Vec4>(t[2])[5], {2 * 0.25f + 0.375f, 0.0625f + 0.375f, 0.25f + 0.375f, 0.5f}, 1e-6f));
        CHECK((read<Vec4>(t[3])[5] == Vec4{0.5f, 0.5f, 0.5f, 0.5f}));
        CHECK(near4(read<Vec4>(t[5])[5], {0.5f - 5 * 0.25f, 0.5f - 0.125f, 0.5f - 0.75f, 0.25f}, 1e-6f));
        const std::vector<uint16_t> last = read<uint16_t>(t[7]);
        CHECK(last[0] == 0x4700 && last[1] == 0x3800 && last[2] == 0x3c00 && last[3] == 0x3400);
    }
    CHECK_NEAR(read<float>(t[4])[5], 4, 0);
    CHECK((read<float>(t[6])[1] == 0.25f));
}

// Targets with a hole between them, and drawing with a depth target only.
TEST_CASE(holes_and_none) {
    Shader ps(SHADER(Pixel, colors8_frag, {bind(BindingType::ConstantBuffer, 0, 0)}));
    Scene s;
    Texture a(target(Format::RGBA8Unorm, 4, 4)), b(target(Format::RGBA8Unorm, 4, 4)), d(target(Format::D32, 4, 4));
    View av(view(a, ViewKind::Color)), bv(view(b, ViewKind::Color)), dv(view(d, ViewKind::Depth));
    s.begin({av, nullptr, bv}, nullptr, 4, 4);
    d3d::setShader(s.list, Stage::Pixel, ps);
    const Vec4 c[8] = {kRed, kGreen, kBlue, kWhite, kWhite, kWhite, kWhite, kWhite};
    constants(s.list, Stage::Pixel, 0, c, sizeof(c));
    s.rect(kFull);
    d3d::setTargets(s.list, 0, nullptr, dv);
    d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth, 1, 0);
    d3d::setShader(s.list, Stage::Pixel, nullptr);
    s.rect(kLeft, 0.25f);
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(a), 4, [](uint32_t, uint32_t) { return R; }), 0);
    CHECK_EQ(differ(read<uint32_t>(b), 4, [](uint32_t, uint32_t) { return B; }), 0);
    CHECK_EQ(differ(read<float>(d), 4, [](uint32_t x, uint32_t) { return x < 2 ? 0.25f : 1.0f; }), 0);
}

TEST_CASE(dual_source) {
    if (!(d3d::getCaps().features & Feature::DualSourceBlend)) { std::printf("  no dual source blending: skipped\n"); return; }
    Shader ps(SHADER(Pixel, dual_frag, {bind(BindingType::ConstantBuffer, 0, 0)}));
    d3d::BlendDesc bd;
    bd.target[0].enable = true; bd.target[0].src = Blend::One; bd.target[0].dst = Blend::Src1Color; bd.target[0].srcAlpha = Blend::One; bd.target[0].dstAlpha = Blend::InvSrc1Alpha;
    Blends blend(d3d::createBlendState(bd));
    Scene s;
    Texture t(target(Format::RGBA32Float, 4, 4));
    View v(view(t, ViewKind::Color));
    s.begin({v}, nullptr, 4, 4);
    const float clear[4] = {1, 2, 4, 8};
    d3d::clearColor(s.list, v, clear);
    d3d::setShader(s.list, Stage::Pixel, ps);
    d3d::setBlendState(s.list, blend);
    const Vec4 c[2] = {{1, 1, 1, 1}, {0.5f, 0.25f, 0, 0.75f}};
    constants(s.list, Stage::Pixel, 0, c, sizeof(c));
    s.rect(kFull);
    CHECK(run(s.list));
    CHECK(near4(read<Vec4>(t)[0], {1.5f, 1.5f, 1, 3}, 1e-6f));
}

// Depth test, then a stencil that counts differently on the two faces.
TEST_CASE(depth_and_stencil) {
    for (Format::Enum format : {Format::D24S8, Format::D32S8}) {
        Scene s;
        Texture t(target(Format::RGBA8Unorm, 8, 8)), d(target(format, 8, 8));
        View v(view(t, ViewKind::Color)), dv(view(d, ViewKind::Depth));
        CHECK(d && dv);
        s.begin({v}, dv, 8, 8);
        const float black[4] = {0, 0, 0, 1};
        d3d::clearColor(s.list, v, black);
        d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth | d3d::ClearFlag::Stencil, 0.5f, 5);
        s.rect(kLeft, kRed, 0.25f);                                                 // default state: Less, write
        s.rect(kFull, kGreen, 0.4f);                                                // hidden on the left
        s.rect(kFull, kBlue, 0.75f);                                                // hidden everywhere

        d3d::DepthDesc dd;
        dd.depthWrite = false; dd.depthCompare = Compare::LessEqual; dd.stencilEnable = true;
        dd.front.pass = StencilOp::Incr; dd.front.depthFail = StencilOp::Zero;
        dd.back.pass = StencilOp::Replace; dd.back.depthFail = StencilOp::Invert;
        Depths faces(d3d::createDepthState(dd));
        d3d::RasterDesc rd;
        rd.cull = d3d::Cull::None;
        Rasters both(d3d::createRasterState(rd));
        d3d::BlendDesc bd;
        bd.target[0].writeMask = 0;
        Blends off(d3d::createBlendState(bd));
        d3d::setRasterState(s.list, both);
        d3d::setBlendState(s.list, off);
        d3d::setDepthState(s.list, faces, 0x42);
        s.rect({-1, 0, 1, 1}, 0.3f);                                                // top half, front: left fails the depth test (0), right counts (6)
        s.rect({1, -1, -1, 0}, 0.3f);                                               // bottom half mirrored, back: left inverted (0xfa), right replaced (0x42)
        dd = d3d::DepthDesc();
        dd.depthEnable = false; dd.stencilEnable = true; dd.stencilReadMask = 0xf0; dd.front.compare = Compare::Equal;
        Depths equal(d3d::createDepthState(dd));
        d3d::setBlendState(s.list, nullptr);
        d3d::setDepthState(s.list, equal, 0x4f);
        s.rect(kFull, kWhite);                                                      // where the high bits are 4
        CHECK(run(s.list));
        CHECK_EQ(differ(read<uint32_t>(t), 8, [](uint32_t x, uint32_t y) { return x < 4 ? R : y < 4 ? G : W; }), 0);
        CHECK_EQ(differ(read<uint8_t>(d, 0, d3d::ClearFlag::Stencil), 8, [](uint32_t x, uint32_t y) { return y < 4 ? (x < 4 ? 0 : 6) : (x < 4 ? 0xfa : 0x42); }), 0);
        if (format == Format::D32S8 || !d3d::isFormatSupported(format, d3d::FormatUse::DepthTarget)) {
            CHECK_EQ(differ(read<float>(d, 0, d3d::ClearFlag::Depth), 8, [](uint32_t x, uint32_t) { return x < 4 ? 0.25f : 0.4f; }), 0);
        } else {
            const std::vector<uint32_t> z = read<uint32_t>(d, 0, d3d::ClearFlag::Depth);
            CHECK_NEAR(double(z[0] & 0xffffff) / 0xffffff, 0.25, 1e-6);
            CHECK_NEAR(double(z[7] & 0xffffff) / 0xffffff, 0.4, 1e-6);
        }
    }
}

TEST_CASE(depth_bias) {
    Shader slope(SHADER(Vertex, slope_vert, {bind(BindingType::ConstantBuffer, 0, 0)}));
    Texture d(target(Format::D32, 8, 8));
    View dv(view(d, ViewKind::Depth));
    auto depth_with = [&](int32_t bias, float scaled, float clamp) {
        Scene s;
        s.begin({}, dv, 8, 8);
        d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth, 1, 0);
        d3d::setShader(s.list, Stage::Vertex, slope);
        d3d::setShader(s.list, Stage::Pixel, nullptr);
        d3d::RasterDesc rd;
        rd.depthBias = bias; rd.slopeScaledDepthBias = scaled; rd.depthBiasClamp = clamp;
        Rasters r(d3d::createRasterState(rd));
        d3d::setRasterState(s.list, r);
        const Vec4 c[2] = {kFull, {0.5f, 0.6f, 0, 0}};
        constants(s.list, Stage::Vertex, 0, c, sizeof(c));
        d3d::draw(s.list, 6);
        CHECK(run(s.list));
        return read<float>(d)[8 * 4 + 3];
    };
    const float slope_x = 0.1f / 8, plain = depth_with(0, 0, 0);
    CHECK_NEAR(plain, 0.5 + 0.1 * 3.5 / 8, 1e-5);
    CHECK_NEAR(depth_with(0, 2, 0) - plain, 2 * slope_x, 2e-5);
    CHECK_NEAR(depth_with(1 << 20, 0, 0) - plain, 0.0625, 2e-2);                    // 2^20 steps of 2^-24 (a float has its own idea of a step)
    if (d3d::getCaps().features & Feature::DepthBiasClamp) CHECK_NEAR(depth_with(0, 4, slope_x) - plain, slope_x, 2e-5);
    CHECK_NEAR(depth_with(0, -1, 0) - plain, -slope_x, 2e-5);
}

TEST_CASE(depth_clip) {
    if (!(d3d::getCaps().features & Feature::DepthClamp)) { std::printf("  no depth clamp: skipped\n"); return; }
    Scene s;
    Texture d(target(Format::D32, 4, 4));
    View dv(view(d, ViewKind::Depth));
    s.begin({}, dv, 4, 4);
    d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth, 0.5f, 0);
    d3d::DepthDesc dd;
    dd.depthCompare = Compare::Always;
    Depths always(d3d::createDepthState(dd));
    d3d::setDepthState(s.list, always);
    d3d::setShader(s.list, Stage::Pixel, nullptr);
    s.rect(kLeft, 1.5f);                                                            // clipped away
    d3d::RasterDesc rd;
    rd.depthClip = false;
    Rasters r(d3d::createRasterState(rd));
    d3d::setRasterState(s.list, r);
    s.rect(kRight, 1.5f);                                                           // stays, at the far end of the viewport
    CHECK(run(s.list));
    CHECK_EQ(differ(read<float>(d), 4, [](uint32_t x, uint32_t) { return x < 2 ? 0.5f : 1.0f; }), 0);
}

TEST_CASE(culling_scissor_viewport) {
    Scene s;
    Texture t(target(Format::RGBA8Unorm, 8, 8));
    View v(view(t, ViewKind::Color));
    s.begin({v}, nullptr, 8, 8);
    const float black[4] = {0, 0, 0, 1};
    d3d::clearColor(s.list, v, black);
    const Vec4 mirrored = {1, -1, -1, 1};
    s.rect(mirrored, kRed);                                                         // the default culls it
    d3d::RasterDesc rd;
    rd.scissor = true;
    Rasters cut(d3d::createRasterState(rd));
    const d3d::ScissorRect sr = {1, 2, 5, 3};
    d3d::setScissors(s.list, 1, &sr);
    d3d::setRasterState(s.list, cut);
    s.rect(kFull, kGreen);
    rd = d3d::RasterDesc();
    rd.frontCounterClockwise = true;
    Rasters other(d3d::createRasterState(rd));
    d3d::setRasterState(s.list, other);                                             // the scissor is off again
    const d3d::Viewport vp = {6, 6, 2, 2, 0, 1};
    d3d::setViewports(s.list, 1, &vp);
    s.rect(mirrored, kBlue);
    s.rect(kFull, kRed);                                                            // now this is the back
    // A viewport that begins outside the target.
    const d3d::Viewport out = {-4, 4, 8, 8, 0, 1};
    d3d::setViewports(s.list, 1, &out);
    d3d::setRasterState(s.list, nullptr);
    s.rect({0, 0, 1, 1}, kWhite);                                                   // its upper right quarter: x 0..3, y 4..7
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(t), 8, [](uint32_t x, uint32_t y) { return y == 2 && x >= 1 && x < 5 ? G : x >= 6 && y >= 6 ? B : x < 4 && y >= 4 ? W : K; }), 0);
    // All state equal: one object.
    Rasters again(d3d::createRasterState(rd));
    CHECK(again.p == other.p);
}

TEST_CASE(sample_mask) {
    if (!(d3d::getCaps().colorSampleCounts & 4)) { std::printf("  no 4 samples: skipped\n"); return; }
    Scene s;
    Shader fetch(SHADER(Pixel, fetch_ms_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1, 0, Dim::Tex2DMS)}));
    Texture ms(target(Format::RGBA8Unorm, 4, 4, 1, 4)), out(target(Format::RGBA8Unorm, 4, 4)), avg(target(Format::RGBA8Unorm, 4, 4));
    View mv(view(ms, ViewKind::Color, Dim::Tex2DMS)), sv(view(ms, ViewKind::Sampled, Dim::Tex2DMS)), ov(view(out, ViewKind::Color));
    CHECK(fetch && ms && mv && sv);
    s.begin({mv}, nullptr, 4, 4);
    const float black[4] = {0, 0, 0, 1};
    d3d::clearColor(s.list, mv, black);
    d3d::setBlendState(s.list, nullptr, nullptr, 0x5);                              // samples 0 and 2
    s.rect(kFull, kWhite);
    d3d::setBlendState(s.list, nullptr);
    d3d::resolve(s.list, avg, 0, ms, 0);
    d3d::View* o = ov; d3d::View* i = sv;
    d3d::setTargets(s.list, 1, &o, nullptr);
    d3d::setTextures(s.list, Stage::Pixel, 0, 1, &i);
    d3d::setShader(s.list, Stage::Pixel, fetch);
    for (int32_t k = 0; k < 4; ++k) {
        const IVec4 at = {0, 0, k, 0};
        constants(s.list, Stage::Pixel, 0, &at, sizeof(at));
        const float x = -1 + k * 0.5f;
        s.rect({x, -1, x + 0.5f, 1});
    }
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(out), 4, [](uint32_t x, uint32_t) { return x % 2 ? K : W; }), 0);
    const uint32_t half = read<uint32_t>(avg)[5] & 0xff;
    CHECK(half == 127 || half == 128);
}

// The depth that is tested is read by the pixel shader in the same draw.
TEST_CASE(read_only_depth) {
    Scene s;
    Shader fetch(SHADER(Pixel, fetch_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 4, 1)}));
    Texture t(target(Format::RGBA32Float, 8, 8)), d(target(Format::D32, 8, 8));
    View v(view(t, ViewKind::Color)), dv(view(d, ViewKind::Depth)), sv(view(d, ViewKind::Sampled));
    d3d::ViewDesc vd;
    vd.kind = ViewKind::Depth; vd.readOnlyDepth = true;
    View ro(d3d::createView(d, vd));
    s.begin({v}, dv, 8, 8);
    const float none[4] = {-1, -1, -1, -1};
    d3d::clearColor(s.list, v, none);
    d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth, 0.75f, 0);
    d3d::setShader(s.list, Stage::Pixel, nullptr);
    s.rect(kLeft, 0.125f);
    d3d::View* c = v; d3d::View* i = sv;
    d3d::setTargets(s.list, 1, &c, ro);
    d3d::setTextures(s.list, Stage::Pixel, 4, 1, &i);
    d3d::setShader(s.list, Stage::Pixel, fetch);
    const IVec4 zero = {0, 0, 0, 0};
    constants(s.list, Stage::Pixel, 0, &zero, sizeof(zero));
    s.rect(kFull, 0.5f);                                                            // behind the left half
    // With the depth view that writes, the same texture slot is empty: zero.
    d3d::setTargets(s.list, 1, &c, dv);
    s.rect({-1, 0, 1, 1}, 0.0625f);
    CHECK(run(s.list));
    CHECK_EQ(differ(read<float>(d), 8, [](uint32_t x, uint32_t y) { return y < 4 ? 0.0625f : x < 4 ? 0.125f : 0.75f; }), 0);
    const std::vector<Vec4> px = read<Vec4>(t);
    int wrong = 0;
    for (uint32_t y = 0; y < 8; ++y) for (uint32_t x = 0; x < 8; ++x) wrong += px[y * 8 + x].x != (y < 4 ? 0.0f : x < 4 ? -1.0f : 0.75f);
    CHECK_EQ(wrong, 0);
}

// Light volumes: many draws that test and read the depth, some also write the stencil, in few passes.
TEST_CASE(read_only_depth_passes) {
    Scene s;
    Shader fetch(SHADER(Pixel, fetch_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 4, 1)}));
    Texture a(target(Format::RGBA32Float, 8, 8)), b(target(Format::RGBA32Float, 8, 8)), d(target(Format::D24S8, 8, 8));
    View av(view(a, ViewKind::Color)), bv(view(b, ViewKind::Color)), dv(view(d, ViewKind::Depth)), sv(view(d, ViewKind::Sampled));
    d3d::ViewDesc vd;
    vd.kind = ViewKind::Depth; vd.readOnlyDepth = true;
    View depth_only(d3d::createView(d, vd));
    vd.readOnlyStencil = true;
    View both(d3d::createView(d, vd));
    d3d::DepthDesc dd;
    dd.stencilEnable = true; dd.front.pass = StencilOp::Incr;                       // the depth write is on: the view says no
    Depths count(d3d::createDepthState(dd));
    s.begin({av}, dv, 8, 8);
    d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth | d3d::ClearFlag::Stencil, 0.75f, 0);
    d3d::setShader(s.list, Stage::Pixel, fetch);
    d3d::View* i = sv;
    d3d::setTextures(s.list, Stage::Pixel, 4, 1, &i);
    d3d::setDepthState(s.list, count);
    const IVec4 zero = {0, 0, 0, 0};
    constants(s.list, Stage::Pixel, 0, &zero, sizeof(zero));
    d3d::Stats before, after;
    d3d::getStats(&before);
    d3d::View* targets[2] = {av, bv};
    for (uint32_t pass = 0; pass < 6; ++pass) {
        d3d::setTargets(s.list, 1, &targets[pass % 2], pass < 4 ? both : depth_only);
        for (uint32_t k = 0; k < 10; ++k) s.rect(kLeft, 0.5f);
    }
    d3d::getStats(&after);
    CHECK_EQ(after.renderPasses - before.renderPasses, uint64_t(7));                 // and one for the clear, which a read-only view cannot do
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint8_t>(d, 0, d3d::ClearFlag::Stencil), 8, [](uint32_t x, uint32_t) { return x < 4 ? 20 : 0; }), 0);
    CHECK_NEAR(read<Vec4>(a)[0].x, 0.75, 1e-6);
    CHECK_NEAR(read<Vec4>(b)[0].x, 0.75, 1e-6);
}

TEST_CASE(comparison_sampler) {
    Scene s;
    Shader shadow(SHADER(Pixel, shadow_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1), bind(BindingType::Sampler, 15, 2)}));
    CHECK(shadow != nullptr);
    Texture d(target(Format::D32, 8, 8)), t(target(Format::R32Float, 8, 8));
    View dv(view(d, ViewKind::Depth)), sv(view(d, ViewKind::Sampled)), v(view(t, ViewKind::Color));
    d3d::SamplerDesc sd;
    sd.minFilter = sd.magFilter = sd.mipFilter = d3d::Filter::Point;
    sd.comparison = true; sd.compare = Compare::LessEqual;
    Sampler lit(d3d::createSampler(sd));
    s.begin({}, dv, 8, 8);
    d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth, 0.8f, 0);
    d3d::setShader(s.list, Stage::Pixel, nullptr);
    s.rect(kLeft, 0.2f);
    d3d::View* c = v; d3d::View* i = sv; d3d::Sampler* sm = lit;
    d3d::setTargets(s.list, 1, &c, nullptr);
    d3d::setTextures(s.list, Stage::Pixel, 0, 1, &i);
    d3d::setSamplers(s.list, Stage::Pixel, 15, 1, &sm);
    d3d::setShader(s.list, Stage::Pixel, shadow);
    const Vec4 ref = {0.5f, 0, 0, 0};
    constants(s.list, Stage::Pixel, 0, &ref, sizeof(ref));
    s.rect(kFull);
    CHECK(run(s.list));
    CHECK_EQ(differ(read<float>(t), 8, [](uint32_t x, uint32_t) { return x < 4 ? 0.0f : 1.0f; }), 0);
}

// Which mip a sampler takes, by its bias and limits, and the filters.
TEST_CASE(sampler_lod_and_filter) {
    Scene s;
    Shader tex(SHADER(Pixel, tex_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1), bind(BindingType::Sampler, 0, 2)}));
    d3d::TextureDesc td = desc2d(Format::R32Float, 16, 16, TextureFlag::Sampled, 0);
    std::vector<std::vector<float>> data;
    std::vector<d3d::SubresourceData> subs;
    for (uint32_t m = 0; m < 5; ++m) data.emplace_back((16 >> m) * (16 >> m), float(m));
    for (uint32_t m = 0; m < 5; ++m) subs.push_back({data[m].data(), (16u >> m) * 4, 0});
    td.data = subs.data();
    Texture mips(d3d::createTexture(td)), out(target(Format::R32Float, 16, 16));
    d3d::getDesc(mips, &td);
    CHECK_EQ(td.mips, 5u);
    View mv(view(mips, ViewKind::Sampled)), v(view(out, ViewKind::Color));
    auto sample = [&](const d3d::SamplerDesc& sd, d3d::View* tv, float scale) {
        Sampler sm(d3d::createSampler(sd));
        s.begin({v}, nullptr, 16, 16);
        d3d::setShader(s.list, Stage::Pixel, tex);
        d3d::Sampler* p = sm;
        d3d::setTextures(s.list, Stage::Pixel, 0, 1, &tv);
        d3d::setSamplers(s.list, Stage::Pixel, 0, 1, &p);
        const Vec4 c[2] = {{scale, scale, 0, 0}, {0, 0, 0, 0}};
        constants(s.list, Stage::Pixel, 0, c, sizeof(c));
        s.rect(kFull);
        CHECK(run(s.list));
        return read<float>(out);
    };
    d3d::SamplerDesc sd;
    sd.addressU = sd.addressV = d3d::Address::Wrap;
    sd.minFilter = sd.magFilter = sd.mipFilter = d3d::Filter::Point;
    CHECK_NEAR(sample(sd, mv, 1)[100], 0, 0);
    CHECK_NEAR(sample(sd, mv, 4)[100], 2, 0);
    sd.lodBias = 1;
    CHECK_NEAR(sample(sd, mv, 4)[100], 3, 0);
    sd.lodBias = -1;
    CHECK_NEAR(sample(sd, mv, 4)[100], 1, 0);
    sd.lodBias = 0; sd.minLod = 3;
    CHECK_NEAR(sample(sd, mv, 1)[100], 3, 0);
    sd.minLod = 0; sd.maxLod = 1;
    CHECK_NEAR(sample(sd, mv, 8)[100], 1, 0);
    sd.maxLod = 1000; sd.lodBias = 1.5f; sd.mipFilter = d3d::Filter::Linear;
    CHECK_NEAR(sample(sd, mv, 1)[100], 1.5, 0.02);
    sd = d3d::SamplerDesc();
    sd.anisotropy = 16;
    CHECK_NEAR(sample(sd, mv, 1)[100], 0, 0.001);
    // Two texels: linear mixes them, and the reductions take one.
    const float two[2] = {1, 3};
    if (d3d::isFormatSupported(Format::R32Float, d3d::FormatUse::Filtered)) {
        Texture pair(texture_with(Format::R32Float, 2, 1, two));
        View pv(view(pair, ViewKind::Sampled));
        sd = d3d::SamplerDesc();
        const std::vector<float> px = sample(sd, pv, 1);
        CHECK_NEAR(px[7], 1 + 2 * (7.5 / 8 - 0.5), 0.02);
        CHECK_NEAR(px[0], 1, 0);
        if (d3d::getCaps().features & Feature::MinMaxFilter) {
            sd.reduction = d3d::Reduction::Maximum;
            CHECK_NEAR(sample(sd, pv, 1)[7], 3, 0);
            sd.reduction = d3d::Reduction::Minimum;
            CHECK_NEAR(sample(sd, pv, 1)[7], 1, 0);
        }
    }
}

TEST_CASE(logic_operation) {
    if (!(d3d::getCaps().features & Feature::LogicOp)) { std::printf("  no logic operations: skipped\n"); return; }
    Scene s;
    Texture t(target(Format::RGBA8Unorm, 4, 4));
    View v(view(t, ViewKind::Color));
    d3d::BlendDesc bd;
    bd.logicEnable = true; bd.logicOp = d3d::LogicOp::Xor;
    Blends x(d3d::createBlendState(bd));
    s.begin({v}, nullptr, 4, 4);
    const float c[4] = {1, 1, 0, 1};
    d3d::clearColor(s.list, v, c);
    d3d::setBlendState(s.list, x);
    s.rect(kLeft, {1, 0, 1, 0});
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(t), 4, [](uint32_t x, uint32_t) { return x < 2 ? 0xffffff00u : 0xff00ffffu; }), 0);
}

TEST_CASE(wireframe) {
    if (!(d3d::getCaps().features & Feature::Wireframe)) { std::printf("  no wireframe: skipped\n"); return; }
    Scene s;
    Texture t(target(Format::RGBA8Unorm, 16, 16));
    View v(view(t, ViewKind::Color));
    d3d::RasterDesc rd;
    rd.wireframe = true;
    Rasters wire(d3d::createRasterState(rd));
    s.begin({v}, nullptr, 16, 16);
    const float black[4] = {0, 0, 0, 1};
    d3d::clearColor(s.list, v, black);
    d3d::setRasterState(s.list, wire);
    s.rect({-0.9f, -0.9f, 0.9f, 0.9f}, kWhite);
    CHECK(run(s.list));
    const std::vector<uint32_t> px = read<uint32_t>(t);
    CHECK(px[16 * 8 + 0] == W || px[16 * 8 + 1] == W);                              // the left edge
    CHECK(px[16 * 4 + 4 + 2] == K && px[16 * 11 + 12] == K);                        // inside of the two triangles
}

TEST_CASE(alpha_to_coverage) {
    if (!(d3d::getCaps().colorSampleCounts & 4)) { std::printf("  no 4 samples: skipped\n"); return; }
    Scene s;
    Texture ms(target(Format::RGBA8Unorm, 8, 8, 1, 4)), avg(target(Format::RGBA8Unorm, 8, 8));
    View mv(view(ms, ViewKind::Color, Dim::Tex2DMS));
    d3d::BlendDesc bd;
    bd.alphaToCoverage = true;
    Blends a2c(d3d::createBlendState(bd));
    s.begin({mv}, nullptr, 8, 8);
    const float black[4] = {0, 0, 0, 0};
    d3d::clearColor(s.list, mv, black);
    d3d::setBlendState(s.list, a2c);
    s.rect({-1, 0, 0, 1}, {1, 0, 0, 0});                                            // no sample
    s.rect({0, 0, 1, 1}, {1, 0, 0, 1});                                             // all
    s.rect({-1, -1, 1, 0}, {1, 0, 0, 0.5f});                                        // about half: the pattern is the GPU's
    d3d::resolve(s.list, avg, 0, ms, 0);
    CHECK(run(s.list));
    const std::vector<uint32_t> px = read<uint32_t>(avg);
    uint32_t sum = 0;
    for (uint32_t i = 32; i < 64; ++i) sum += px[i] & 0xff;
    CHECK_EQ(px[0] & 0xff, 0u); CHECK_EQ(px[7] & 0xff, 255u);
    CHECK_NEAR(sum / 32.0, 127.5, 64);
}

// The state that a list begins with, and after clearState, is the default; topologies.
TEST_CASE(defaults_and_topologies) {
    Scene s;
    Texture t(target(Format::RGBA8Unorm, 8, 8));
    View v(view(t, ViewKind::Color));
    s.begin({v}, nullptr, 8, 8);
    const float black[4] = {0, 0, 0, 1};
    d3d::clearColor(s.list, v, black);
    d3d::clearState(s.list);
    d3d::draw(s.list, 6);                                                           // nothing bound: nothing happens, no crash
    d3d::View* c = v;
    d3d::setTargets(s.list, 1, &c, nullptr);
    const d3d::Viewport vp = {0, 0, 8, 8, 0, 1};
    d3d::setViewports(s.list, 1, &vp);
    d3d::setShader(s.list, Stage::Vertex, s.quad);
    d3d::setShader(s.list, Stage::Pixel, s.color);
    d3d::setTopology(s.list, d3d::Topology::TriangleStrip);
    constants(s.list, Stage::Pixel, 0, &kGreen, sizeof(kGreen));
    const Vec4 q[2] = {kFull, {0.5f, 0, 0, 0}};
    constants(s.list, Stage::Vertex, 0, q, sizeof(q));
    d3d::draw(s.list, 3);                                                           // one triangle: the upper left half
    d3d::setTopology(s.list, d3d::Topology::LineList);
    constants(s.list, Stage::Pixel, 0, &kRed, sizeof(kRed));
    const Vec4 l[2] = {{-1, -0.0625f, 1, 0.0625f}, {0.5f, 0, 0, 0}};
    constants(s.list, Stage::Vertex, 0, l, sizeof(l));
    d3d::draw(s.list, 2);                                                           // a line along y = 0.0625: row 3
    CHECK(run(s.list));
    const std::vector<uint32_t> px = read<uint32_t>(t);
    CHECK(px[0] == G && px[8 * 6] == G && px[8 * 7 + 7] == K);
    CHECK(px[8 * 3 + 2] == R && px[8 * 3 + 6] == R && px[8 * 5 + 6] == K);
}

static void cases() {
    RUN(eight_targets);
    RUN(holes_and_none);
    RUN(dual_source);
    RUN(depth_and_stencil);
    RUN(depth_bias);
    RUN(depth_clip);
    RUN(culling_scissor_viewport);
    RUN(sample_mask);
    RUN(read_only_depth);
    RUN(read_only_depth_passes);
    RUN(comparison_sampler);
    RUN(sampler_lod_and_filter);
    RUN(logic_operation);
    RUN(wireframe);
    RUN(alpha_to_coverage);
    RUN(defaults_and_topologies);
}
D3D_TEST_MAIN(cases)
