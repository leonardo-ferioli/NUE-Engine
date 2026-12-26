// What a title does before its first frame: device, interfaces, adapter, swap chain, layouts. And what happens when it asks for something that is not there.
#include "title.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include "xone/xg.hpp"
#include <cmath>

using namespace d3d11x_test;

TEST_CASE(device_and_swap_chain) {
    Title t;
    void *same = nullptr, *x = nullptr, *immediate = nullptr, *owner = nullptr, *device = nullptr;
    CHECK_EQ(t.method<HResult>(t.device, 0, &kDevice, &same), abi::S_Ok); CHECK_EQ(same, t.device);
    CHECK_EQ(t.method<HResult>(t.device, 0, &kDeviceX, &x), abi::S_Ok); CHECK_EQ(x, t.device);
    t.method(t.device, 41, &immediate); CHECK_EQ(immediate, t.context);
    t.method(t.context, 3, &owner); CHECK_EQ(owner, t.device);
    CHECK_EQ(t.method<HResult>(t.context, 0, &kContextX, &x), abi::S_Ok); CHECK_EQ(x, t.context);
    CHECK_EQ(t.on<uint32_t>(t.context, 112), 0u);
    t.on(t.context, 196, 1u);

    void *adapter = nullptr, *output = nullptr, *factory = nullptr, *chain = nullptr, *image = nullptr;
    CHECK_EQ(t.method<HResult>(t.device, 0, &kDxgiDevice, &device), abi::S_Ok); CHECK(device != t.device);
    CHECK_EQ(t.method<HResult>(device, 8, &adapter), abi::S_Ok);
    CHECK_EQ(t.method<HResult>(adapter, 8, 0u, &output), abi::S_Ok); CHECK(output != nullptr);
    void* second = &t;
    CHECK(t.method<HResult>(adapter, 8, 1u, &second) < 0); CHECK(second == nullptr);
    CHECK_EQ(t.method<HResult>(adapter, 7, &kFactory, &factory), abi::S_Ok);
    const xo::SwapChainDescAbi d{1920, 1080, 28, 0, 1, 0, 0x20, 2, 0, 3, 0, 0};
    CHECK_EQ(t.method<HResult>(factory, 17, t.device, static_cast<void*>(&t), &d, static_cast<void*>(nullptr), &chain), abi::S_Ok);
    CHECK_EQ(t.method<HResult>(chain, 10, 0u, &kTexture2D, &image), abi::S_Ok);
    xo::Texture2DDescAbi seen{};
    t.method(image, 12, &seen);
    CHECK_EQ(seen.width, 1920u); CHECK_EQ(seen.height, 1080u); CHECK_EQ(seen.format, 28u);
    void* target = t.create(9, image, static_cast<void*>(nullptr));
    const float red[4] = {1, 0, 0, 1};
    t.on(t.context, 50, target, red);
    const uint64_t before = t.gpu.calls();
    const uint8_t parameters[0x38] = {};
    CHECK_EQ(t.import<HResult>("d3d11_x.dll", "DXGIXPresentArray", 1u, 0u, 0u, 1u, &chain, parameters), abi::S_Ok);
    CHECK(t.gpu.calls() > before); CHECK_EQ(xo::stats().frames, uint64_t(1));
    CHECK_EQ(t.release(target), 0u); t.release(image); CHECK_EQ(t.release(chain), 0u); CHECK_EQ(t.release(factory), 0u); CHECK_EQ(t.release(adapter), 0u);

    std::vector<float> gamma(6 + 3 * 1025);
    const auto curve = [&](float power) {
        for (int i = 0; i < 6; ++i) gamma[size_t(i)] = i < 3 ? 1.0f : 0.0f;
        for (size_t i = 0; i < 3 * 1025; ++i) gamma[6 + i] = std::pow(float(i / 3) / 1024, power);
        return t.method<HResult>(output, 15, gamma.data());
    };
    const size_t quiet = t.log.size();
    CHECK_EQ(curve(1), abi::S_Ok); CHECK_EQ(t.log.size(), quiet);
    CHECK_EQ(curve(1.5f), abi::S_Ok); CHECK_EQ(curve(2), abi::S_Ok); CHECK_EQ(t.log.size(), quiet + 1);     // not applied, said once
    CHECK_EQ(t.release(output), 0u);

    const uint32_t pages[2] = {0, 1};
    CHECK_EQ(t.import<HResult>("d3d11_x.dll", "D3DMapEsramMemory", 1u, static_cast<void*>(&t), 2u, pages), abi::S_Ok);
}

TEST_CASE(missing_methods_have_names) {
    {
        Title t;
        std::string text;
        try { t.method(t.device, 29, 28u, &text); } catch (const std::runtime_error& e) { text = e.what(); }
        CHECK(text.find("ID3D11Device::CheckFormatSupport") != std::string::npos);
        try { t.on(t.context, 37, 0u); } catch (const std::runtime_error& e) { text = e.what(); }
        CHECK(text.find("SOSetTargets") != std::string::npos);
        try { t.on(t.context, 170, 0u); } catch (const std::runtime_error& e) { text = e.what(); }
        CHECK(text.find("slot 170") != std::string::npos);
        const xo::BufferDescAbi bad{0, 0, 4, 0, 0, 0, 0, 0};
        void* out = nullptr;
        text.clear();
        try { t.method<HResult>(t.device, 3, &bad, static_cast<void*>(nullptr), &out); } catch (const std::runtime_error& e) { text = e.what(); }
        CHECK(text.find("CreateBuffer") != std::string::npos);
    }
    Title t(true);                                  // probing: each is said once, and the title goes on
    const size_t before = t.log.size();
    CHECK_EQ(t.on<uint32_t>(t.context, 37, 0u), 0u); t.on(t.context, 37, 0u);
    CHECK_EQ(t.log.size(), before + 1); CHECK(t.log.back().find("SOSetTargets") != std::string::npos);
    const xo::BufferDescAbi bad{0, 0, 4, 0, 0, 0, 0, 0};
    void* out = t.create(3, &bad, static_cast<void*>(nullptr));
    t.on(t.context, 17, 0u, 1u, &out);
    CHECK_EQ(t.release(out), 0u);
}

TEST_CASE(layouts) {
    Title t;
    using Desc = xo::TiledDescAbi<xo::Texture2DDescAbi>;
    const uint32_t mode = t.import<uint32_t>("xg_x.dll", "XGComputeOptimalTileMode", 3u, 71u, 512u, 256u, 1u, 1u, 8u, 0u);
    CHECK_EQ(mode, uint32_t(tiling::Thin2D));
    const Desc d{{512, 256, 10, 1, 71, 1, 0, 1, 8, 0, 0, 0, 0}, mode, 0};
    std::vector<uint8_t> room(sizeof(xo::LayoutAbi), 0xcd);
    xo::LayoutAbi& l = *reinterpret_cast<xo::LayoutAbi*>(room.data());
    CHECK_EQ(t.import<HResult>("xg_x.dll", "XGComputeTexture2DLayout", &d, &l), abi::S_Ok);
    tiling::Layout want;
    CHECK(tiling::compute(xo::convert(d.d), mode, want));
    CHECK_EQ(l.bytes, want.size); CHECK_EQ(l.levels, 10u); CHECK_EQ(l.plane_count, 1u); CHECK_EQ(l.planes[0].element_bytes, 8u);
    CHECK_EQ(l.planes[0].levels[0].width, 128u); CHECK_EQ(l.planes[0].levels[0].pitch_pixels, 512u); CHECK_EQ(l.planes[0].levels[1].offset, want.planes[0].levels[1].offset);
    CHECK_EQ(int(room[0x18 + 0x460]), 0xcd);        // planes that are not there stay as they were
    void* computer = nullptr;
    CHECK_EQ(t.import<HResult>("xg_x.dll", "XGCreateTexture2DComputer", &d, &computer), abi::S_Ok);
    CHECK_EQ(t.method<uint64_t>(computer, 4, 0u, 1u, uint64_t(9), 5u, 0u, 0u), tiling::element_offset(want, 0, 1, 9, 5, 0));
    CHECK_EQ(t.method<uint32_t>(computer, 1), 0u);

    uint32_t depth = 99, stencil = 99;
    CHECK_EQ(t.import<HResult>("xg_x.dll", "XGComputeOptimalDepthStencilTileModes", 39u, 1024u, 1024u, 4u, 1u, 1u, &depth, &stencil), abi::S_Ok);
    CHECK(tiling::valid(depth) && depth == stencil);
}

TEST_CASE(raw_samplers) {
    Title t;
    xo::SamplerDescAbi d{0x55, 1, 4, 3, -0.5f, 8, 4, {0, 0, 0, 0}, 0, 13};
    void* s = t.create(23, &d);
    xo::RawSampler raw{};
    t.method(s, 9, &raw);
    raw.word[3] = (raw.word[3] & 0x3fffffff) | 0x80000000;              // white border
    void* white = t.create(67, &raw);
    xo::SamplerDescAbi back{};
    t.method(white, 8, &back);
    CHECK_EQ(back.filter, 0x55u); CHECK_EQ(back.u, 1u); CHECK_EQ(back.v, 4u); CHECK_EQ(back.w, 3u); CHECK_EQ(back.anisotropy, 8u);
    CHECK_NEAR(back.mip_bias, -0.5, 1e-6); CHECK_NEAR(back.max_lod, 13, 1e-6); CHECK_NEAR(back.border[0], 1, 0); CHECK_NEAR(back.border[3], 1, 0);
    for (const uint32_t filter : {0u, 1u, 4u, 5u, 0x10u, 0x11u, 0x14u, 0x15u, 0x94u, 0x95u, 0xd5u}) {
        SamplerDesc a;
        a.filter = filter; a.comparison = filter & 0x80 ? Comparison::Less : Comparison::Never; a.min_lod = 0; a.max_lod = 15;
        CHECK_EQ(xo::decode(xo::encode(a)).filter, filter);
        CHECK(!(filter & 0x80) || xo::decode(xo::encode(a)).comparison == Comparison::Less);
    }
    t.release(s); t.release(white);
}

TEST_MAIN_BEGIN
    RUN(device_and_swap_chain);
    RUN(missing_methods_have_names);
    RUN(layouts);
    RUN(raw_samplers);
TEST_MAIN_END
