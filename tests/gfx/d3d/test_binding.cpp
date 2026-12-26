// Items 1 to 3 of docs/NUE_BGFX.md: textures and samplers apart in sparse slots, constant buffers with offsets, SPIR-V with a table for every stage.
#include "d3d_test.h"

#include <algorithm>

// Resources spread over t0 .. t127, more than bgfx can bind at all.
TEST_CASE(sparse_slots) {
    constexpr uint32_t kTextures = 40, kWidth = 42;
    if (d3d::getCaps().maxTexturesPerStage < kTextures + 1) { std::printf("  only %u textures per stage: skipped\n", d3d::getCaps().maxTexturesPerStage); return; }
    std::vector<d3d::Binding> table;
    std::vector<Texture> textures;
    std::vector<View> views;
    for (uint32_t i = 0; i < kTextures; ++i) {
        const uint8_t slot = uint8_t(i * 3);
        table.push_back(bind(BindingType::Texture, slot, i, 1));
        const Vec4 texel = {float(i + 1), float(i) * 0.5f, -float(i), float(slot)};
        textures.emplace_back(texture_with(Format::RGBA32Float, 1, 1, &texel));
        views.emplace_back(view(textures.back(), ViewKind::Sampled));
    }
    table.push_back(bind(BindingType::TexelBuffer, 127, 40, 1, Dim::Buffer));
    table.push_back(bind(BindingType::RawBuffer, 1, 41, 1, Dim::Buffer));
    Buffer numbers(buffer_of(std::vector<Vec4>{{0, 0, 0, 0}, {1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}}, BufferUse::TexelBuffer | BufferUse::Storage));
    View typed(view(numbers, ViewKind::Sampled, Format::RGBA32Float)), structured(view(numbers, ViewKind::Raw));

    Scene s;
    const char* error = nullptr;
    Shader many(shader(Stage::Pixel, many_frag, sizeof(many_frag), table, "many", &error));
    CHECK_STR(error, "");
    CHECK(many != nullptr);
    Texture t(target(Format::RGBA32Float, kWidth, 1));
    View rt(view(t, ViewKind::Color));
    s.begin({rt}, nullptr, kWidth, 1);
    d3d::setShader(s.list, Stage::Pixel, many);
    for (uint32_t i = 0; i < kTextures; ++i) { d3d::View* v = views[i]; d3d::setTextures(s.list, Stage::Pixel, i * 3, 1, &v); }
    d3d::View* a = typed; d3d::View* b = structured;
    d3d::setTextures(s.list, Stage::Pixel, 127, 1, &a);
    d3d::setTextures(s.list, Stage::Pixel, 1, 1, &b);
    s.rect(kFull);
    CHECK(run(s.list));
    const std::vector<Vec4> px = read<Vec4>(t);
    for (uint32_t i = 0; i < kTextures; ++i) CHECK((px[i] == Vec4{float(i + 1), float(i) * 0.5f, -float(i), float(i * 3)}));
    CHECK((px[40] == Vec4{5, 6, 7, 8}));
    CHECK((px[41] == Vec4{9, 10, 11, 12}));
}

// 16 samplers on one texture, told apart by what they do at its border.
TEST_CASE(sixteen_samplers) {
    if (d3d::getCaps().maxSamplersPerStage < 16) { std::printf("  only %u samplers per stage: skipped\n", d3d::getCaps().maxSamplersPerStage); return; }
    std::vector<d3d::Binding> table;
    std::vector<Sampler> samplers;
    const float texels[2] = {0.25f, 0.75f};
    Texture t(texture_with(Format::R32Float, 2, 1, texels));
    View tv(view(t, ViewKind::Sampled));
    const bool any = d3d::getCaps().features & Feature::CustomBorderColor;
    float want[16];
    for (uint32_t i = 0; i < 16; ++i) {
        table.push_back(bind(BindingType::Sampler, uint8_t(i), i));
        d3d::SamplerDesc sd;
        sd.minFilter = sd.magFilter = d3d::Filter::Point;
        switch (i % 4) {
        case 0: sd.addressU = d3d::Address::Wrap; want[i] = 0.25f; break;       // u = 1.25 is the first texel again
        case 1: sd.addressU = d3d::Address::Clamp; want[i] = 0.75f; break;
        case 2: sd.addressU = d3d::Address::Mirror; want[i] = 0.75f; break;
        default:
            sd.addressU = d3d::Address::Border;
            want[i] = i == 3 ? 0.0f : i == 7 ? 1.0f : float(i) / 16;
            sd.border[0] = sd.border[1] = sd.border[2] = want[i];
            sd.border[3] = 1.0f;
            if (!any && i > 7) want[i] = -1;                                    // the nearest of the fixed ones: not looked at
        }
        samplers.emplace_back(d3d::createSampler(sd));
    }
    table.push_back(bind(BindingType::Texture, 77, 16));
    Scene s;
    Shader ps(shader(Stage::Pixel, samplers_frag, sizeof(samplers_frag), table, "samplers"));
    CHECK(ps != nullptr);
    Texture out(target(Format::RGBA32Float, 16, 1));
    View rt(view(out, ViewKind::Color));
    s.begin({rt}, nullptr, 16, 1);
    d3d::setShader(s.list, Stage::Pixel, ps);
    d3d::View* v = tv;
    d3d::setTextures(s.list, Stage::Pixel, 77, 1, &v);
    d3d::Sampler* all[16];
    for (uint32_t i = 0; i < 16; ++i) all[i] = samplers[i];
    d3d::setSamplers(s.list, Stage::Pixel, 0, 16, all);
    s.rect(kFull);
    CHECK(run(s.list));
    const std::vector<Vec4> px = read<Vec4>(out);
    for (uint32_t i = 0; i < 16; ++i) if (want[i] >= 0) CHECK_NEAR(px[i].x, want[i], 0.004);
    // Equal descriptions are one object.
    Sampler again(d3d::createSampler(d3d::SamplerDesc())), twice(d3d::createSampler(d3d::SamplerDesc()));
    CHECK(again.p == twice.p);
}

// 14 constant buffers of 4,096 vectors, indexed with a number from the pixel's position, half of them at an offset in one big buffer.
TEST_CASE(constant_buffers) {
    if (d3d::getCaps().maxConstantBufferSize < 65536 || d3d::getCaps().maxConstantBuffersPerStage < 14) {
        std::printf("  %u buffers of %u bytes per stage: skipped\n", d3d::getCaps().maxConstantBuffersPerStage, d3d::getCaps().maxConstantBufferSize);
        return;
    }
    std::vector<d3d::Binding> table;
    std::vector<Vec4> data(14 * 4096);
    for (uint32_t i = 0; i < data.size(); ++i) data[i] = {float(i), float(i % 4096), float(i / 4096), 1};
    Buffer big(buffer_of(std::vector<Vec4>(data.begin(), data.begin() + 7 * 4096), BufferUse::Constant));
    std::vector<Buffer> own;
    for (uint32_t i = 0; i < 14; ++i) {
        table.push_back(bind(BindingType::ConstantBuffer, uint8_t(i), i));
        if (i >= 7) own.emplace_back(buffer(65536, BufferUse::Constant, &data[i * 4096], i % 2 ? d3d::Memory::Upload : d3d::Memory::Gpu));
    }
    Scene s;
    Shader ps(shader(Stage::Pixel, constants_frag, sizeof(constants_frag), table, "constants"));
    CHECK(ps != nullptr);
    Texture out(target(Format::RGBA32Float, 14, 16));
    View rt(view(out, ViewKind::Color));
    s.begin({rt}, nullptr, 14, 16);
    d3d::setShader(s.list, Stage::Pixel, ps);
    for (uint32_t i = 0; i < 14; ++i) {
        if (i < 7) d3d::setConstantBuffer(s.list, Stage::Pixel, i, big, i * 65536, 65536);
        else d3d::setConstantBuffer(s.list, Stage::Pixel, i, own[i - 7]);
    }
    s.rect(kFull);
    CHECK(run(s.list));
    const std::vector<Vec4> px = read<Vec4>(out);
    int wrong = 0;
    for (uint32_t y = 0; y < 16; ++y) for (uint32_t x = 0; x < 14; ++x) wrong += !(px[y * 14 + x] == data[x * 4096 + y * 273]);
    CHECK_EQ(wrong, 0);
}

// Constants larger than a phone's 16 KB: the same setConstantBuffer, read through a storage buffer block, in the vertex shader too.
TEST_CASE(constants_as_storage) {
    CHECK(d3d::getCaps().maxStorageBuffersPerStage >= 4);
    std::vector<Vec4> data(3 * 2048);
    for (uint32_t i = 0; i < data.size(); ++i) data[i] = {float(i), 1, 2, 3};
    data[2046] = kFull;
    Buffer b(buffer_of(data, BufferUse::Constant));
    const char* error = nullptr;
    Shader vs(shader(Stage::Vertex, big_vert, sizeof(big_vert), {bind(BindingType::ConstantStorage, 5, 0)}, "big", &error));
    CHECK_STR(error, "");
    Shader ps(SHADER(Pixel, big_frag, {bind(BindingType::ConstantStorage, 0, 0), bind(BindingType::ConstantStorage, 13, 1), bind(BindingType::ConstantBuffer, 1, 2)}));
    CHECK(vs && ps);
    Texture out(target(Format::RGBA32Float, 4, 3));
    View rt(view(out, ViewKind::Color));
    for (int kind = 0; kind < 3; ++kind) {
        Scene s;
        s.begin({rt}, nullptr, 4, 3);
        d3d::setShader(s.list, Stage::Vertex, vs);
        d3d::setShader(s.list, Stage::Pixel, ps);
        d3d::setConstantBuffer(s.list, Stage::Vertex, 5, b, 0, 32768);
        d3d::setConstantBuffer(s.list, Stage::Pixel, 0, b, 32768, 32768);
        if (kind == 0) d3d::setConstantBuffer(s.list, Stage::Pixel, 13, b, 65536);                          // the rest of the buffer
        if (kind == 1) constants(s.list, Stage::Pixel, 13, &data[4096], 32768);                             // from the list's memory
        d3d::setConstantBuffer(s.list, Stage::Pixel, 1, b, 32768 + 256);                                    // as a uniform block, although more is bound than it can see
        d3d::draw(s.list, 6);
        CHECK(run(s.list));
        const std::vector<Vec4> px = read<Vec4>(out);
        int wrong = 0;
        for (uint32_t y = 0; y < 3; ++y) {
            const uint32_t i = y * 682 + 1;
            wrong += !(px[y * 4] == data[2047]) + !(px[y * 4 + 1] == data[2048 + i]) + !(px[y * 4 + 2] == (kind == 2 ? Vec4{0, 0, 0, 0} : data[4096 + i])) + !(px[y * 4 + 3] == data[2048 + 16]);
        }
        CHECK_EQ(wrong, 0);
    }
}

// Many small draws, each with its own constants: the order counts, and so does which offset each one had.
TEST_CASE(constants_of_many_draws) {
    Scene s;
    Texture out(target(Format::RGBA32Float, 64, 4));
    View rt(view(out, ViewKind::Color));
    s.begin({rt}, nullptr, 64, 4);
    for (uint32_t i = 0; i < 1000; ++i) {
        const uint32_t x = i % 64;
        s.rect({-1 + x / 32.0f, -1, 1, 1}, {float(i), float(x), 0, 1});
    }
    CHECK(run(s.list));
    const std::vector<Vec4> px = read<Vec4>(out);
    int wrong = 0;
    for (uint32_t x = 0; x < 64; ++x) {
        const uint32_t last = x < 1000 % 64 ? 960 + x : 960 + 1000 % 64 - 1;       // the last draw that covered it
        wrong += !(px[64 * 2 + x] == Vec4{float(last), float(last % 64), 0, 1});
    }
    CHECK_EQ(wrong, 0);
}

// Draws that change where their constants are, and go back and forth between two buffers: few descriptor sets, and each draw sees its own numbers.
TEST_CASE(sets_are_used_again) {
    const uint32_t step = 64;                       // of vectors: 1 KB, a multiple of every alignment
    std::vector<Vec4> data(256 * step);
    std::vector<Buffer> both;
    for (uint32_t b = 0; b < 2; ++b) {
        for (uint32_t i = 0; i < 256; ++i) data[i * step] = {float(i), float(b), 0, 1};
        both.emplace_back(buffer_of(data, BufferUse::Constant));
    }
    Scene s;
    Texture out(target(Format::RGBA32Float, 256, 1));
    View rt(view(out, ViewKind::Color));
    s.begin({rt}, nullptr, 256, 1);
    d3d::Stats before, after;
    d3d::getStats(&before);
    for (uint32_t i = 0; i < 256; ++i) {
        d3d::setConstantBuffer(s.list, Stage::Pixel, 0, both[i / 3 % 2], i * step * 16, 256);
        s.rect({-1 + i / 128.0f, -1, -1 + (i + 1) / 128.0f, 1});
    }
    d3d::getStats(&after);
    CHECK(run(s.list));
    CHECK(after.descriptorSets - before.descriptorSets < 16);
    const std::vector<Vec4> px = read<Vec4>(out);
    int wrong = 0;
    for (uint32_t i = 0; i < 256; ++i) wrong += !(px[i] == Vec4{float(i), float(i / 3 % 2), 0, 1});
    CHECK_EQ(wrong, 0);
}

// A compute shader with every kind of storage view, and the hidden counter.
TEST_CASE(compute_storage) {
    Shader cs(SHADER(Compute, mix_comp, {bind(BindingType::ConstantBuffer, 13, 0, 2), bind(BindingType::RawBuffer, 100, 1, 2, Dim::Buffer), bind(BindingType::StorageBuffer, 5, 1, 0, Dim::Buffer),
        bind(BindingType::StorageTexture, 0, 2, 0, Dim::Tex2D, Numeric::Uint), bind(BindingType::StorageTexelBuffer, 7, 3, 0, Dim::Buffer), bind(BindingType::Counter, 5, 4, 0, Dim::Buffer)}));
    CHECK(cs != nullptr);
    std::vector<uint32_t> numbers(64 + 128);
    for (uint32_t i = 0; i < numbers.size(); ++i) numbers[i] = i * i;
    const uint32_t skip = 256;                                                      // bytes, a multiple of every alignment
    Buffer in(buffer_of(numbers, BufferUse::Storage)), out(buffer_of(std::vector<uint32_t>(128, 0xffffffffu), BufferUse::Storage)), typed(buffer(256, BufferUse::StorageTexel));
    Texture image(d3d::createTexture(desc2d(Format::R32Uint, 64, 4, TextureFlag::Storage)));
    d3d::ViewDesc vd;
    vd.kind = ViewKind::Storage; vd.dim = Dim::Buffer; vd.size = 256; vd.counter = true;
    View src(view(in, ViewKind::Raw, Format::Unknown, skip)), dst(d3d::createView(out, vd)), iv(view(image, ViewKind::Storage)), tv(view(typed, ViewKind::Storage, Format::R32Float));
    CHECK(src && dst && iv && tv);
    Buffer count(buffer(8, 0));

    List l(d3d::createCommandList("compute"));
    d3d::begin(l);
    const uint32_t zero[4] = {7, 7, 7, 7};
    d3d::clearStorageUint(l, iv, zero);
    d3d::setShader(l, Stage::Compute, cs);
    const UVec4 k = {3, 5, 0, 0};
    constants(l, Stage::Compute, 13, &k, sizeof(k));
    d3d::View* v = src;
    d3d::setTextures(l, Stage::Compute, 100, 1, &v);
    d3d::View* storage[8] = {iv, nullptr, nullptr, nullptr, nullptr, dst, nullptr, tv};
    const uint32_t counters[8] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, 1000, UINT32_MAX, UINT32_MAX};
    d3d::setStorage(l, true, 0, 8, storage, counters);
    d3d::dispatch(l, 16, 1, 1);
    d3d::copyCounter(l, count, 4, dst);
    CHECK(run(l));
    const std::vector<uint32_t> o = read<uint32_t>(out.p);
    int wrong = 0;
    for (uint32_t i = 0; i < 128; ++i) wrong += o[i] != (i < 64 ? numbers[i + skip / 4] * 3 + 5 : 0xffffffffu);
    CHECK_EQ(wrong, 0);
    const std::vector<uint32_t> px = read<uint32_t>(image.p);
    for (uint32_t i = 0; i < 64; ++i) wrong += px[64 + i] != i + 100 || px[i] != 7 || px[128 + i] != 7;
    CHECK_EQ(wrong, 0);
    const std::vector<float> f = read<float>(typed.p);
    for (uint32_t i = 0; i < 64; ++i) wrong += f[i] != float(i) * 0.5f;
    CHECK_EQ(wrong, 0);
    CHECK_EQ(read<uint32_t>(count.p)[1], 1064u);
}

// One point becomes a rectangle in each of four layers, each with its own viewport.
TEST_CASE(geometry_shader) {
    const uint32_t want = Feature::GeometryShader | Feature::MultiViewport;
    if ((d3d::getCaps().features & want) != want) { std::printf("  no geometry shader or one viewport only: skipped\n"); return; }
    Shader vs(SHADER(Vertex, point_vert, {})), gs(SHADER(Geometry, layers_geom, {bind(BindingType::ConstantBuffer, 2, 0)})), ps(SHADER(Pixel, pass_frag, {}));
    CHECK(vs && gs && ps);
    Texture out(target(Format::RGBA8Unorm, 8, 8, 4));
    View rt(view(out, ViewKind::Color, Dim::Tex2DArray));
    List l(d3d::createCommandList("geometry"));
    d3d::begin(l);
    d3d::View* c = rt;
    d3d::setTargets(l, 1, &c, nullptr);
    const float grey[4] = {0.2f, 0.2f, 0.2f, 1};
    d3d::clearColor(l, rt, grey);
    const d3d::Viewport vp[4] = {{0, 0, 8, 8, 0, 1}, {4, 0, 4, 8, 0, 1}, {0, 4, 8, 4, 0, 1}, {2, 2, 2, 2, 0, 1}};
    d3d::setViewports(l, 4, vp);
    d3d::setTopology(l, d3d::Topology::PointList);
    d3d::setShader(l, Stage::Vertex, vs);
    d3d::setShader(l, Stage::Geometry, gs);
    d3d::setShader(l, Stage::Pixel, ps);
    const Vec4 colors[4] = {{1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}, {1, 1, 0, 1}};
    constants(l, Stage::Geometry, 2, colors, sizeof(colors));
    d3d::draw(l, 1);
    CHECK(run(l));
    const uint32_t rgba[4] = {0xff0000ffu, 0xff00ff00u, 0xffff0000u, 0xff00ffffu};
    int wrong = 0;
    for (uint32_t i = 0; i < 4; ++i) {
        const std::vector<uint32_t> px = read<uint32_t>(out.p, i);
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
            const bool in = x >= vp[i].x && x < vp[i].x + vp[i].width && y >= vp[i].y && y < vp[i].y + vp[i].height;
            wrong += px[size_t(y) * 8 + x] != (in ? rgba[i] : 0xff333333u);
        }
    }
    CHECK_EQ(wrong, 0);
}

// 1D, arrays, 3D, cubes, a plain view where the shader has an array, and an array of descriptors.
TEST_CASE(texture_shapes) {
    d3d::TextureDesc td;
    td.format = Format::R32Float;
    auto make = [&](Dim::Enum dim, uint32_t w, uint32_t h, uint32_t depth, uint32_t layers, uint32_t flags, float base) {
        std::vector<float> data(size_t(w) * h * depth * layers);
        for (size_t i = 0; i < data.size(); ++i) data[i] = base + float(i);
        std::vector<d3d::SubresourceData> subs;
        for (uint32_t i = 0; i < layers; ++i) subs.push_back({&data[size_t(i) * w * h * depth], w * 4, w * h * 4});
        td.dim = dim; td.width = w; td.height = h; td.depth = depth; td.layers = layers; td.flags = TextureFlag::Sampled | flags; td.data = subs.data();
        return d3d::createTexture(td);
    };
    Texture t1(make(Dim::Tex1D, 2, 1, 1, 1, 0, 10)), t1a(make(Dim::Tex1D, 2, 1, 1, 2, 0, 20)), t2a(make(Dim::Tex2D, 2, 2, 1, 3, 0, 30)), t3(make(Dim::Tex3D, 2, 2, 2, 1, 0, 50)),
        tc(make(Dim::Tex2D, 1, 1, 1, 6, TextureFlag::Cube, 60)), one(make(Dim::Tex2D, 2, 1, 1, 1, 0, 70)), g0(make(Dim::Tex2D, 1, 1, 1, 1, 0, 80)), g1(make(Dim::Tex2D, 1, 1, 1, 1, 0, 81));
    View v[] = {view(t1, ViewKind::Sampled, Dim::Tex1D), view(t1a, ViewKind::Sampled, Dim::Tex1DArray), view(t2a, ViewKind::Sampled, Dim::Tex2DArray), view(t3, ViewKind::Sampled, Dim::Tex3D),
        view(tc, ViewKind::Sampled, Dim::Cube), view(one, ViewKind::Sampled), view(g0, ViewKind::Sampled), view(g1, ViewKind::Sampled)};
    Shader cs(SHADER(Compute, shapes_comp, {bind(BindingType::Texture, 0, 0, 0, Dim::Tex1D), bind(BindingType::Texture, 1, 1, 0, Dim::Tex1DArray), bind(BindingType::Texture, 2, 2, 0, Dim::Tex2DArray),
        bind(BindingType::Texture, 3, 3, 0, Dim::Tex3D), bind(BindingType::Texture, 4, 4, 0, Dim::Cube), bind(BindingType::Sampler, 9, 5), bind(BindingType::Texture, 5, 6, 0, Dim::Tex2DArray),
        bind(BindingType::Texture, 6, 7, 0, Dim::Tex2D, Numeric::Float, 3), bind(BindingType::StorageBuffer, 0, 8, 0, Dim::Buffer)}));
    CHECK(cs != nullptr);
    Buffer out(buffer(64, BufferUse::Storage));
    View uav(view(out, ViewKind::Storage));
    Sampler point(d3d::createSampler(d3d::SamplerDesc()));
    List l(d3d::createCommandList("shapes"));
    d3d::begin(l);
    d3d::setShader(l, Stage::Compute, cs);
    for (uint32_t i = 0; i < 8; ++i) { d3d::View* p = v[i]; CHECK(p != nullptr); d3d::setTextures(l, Stage::Compute, i, 1, &p); }     // slot 8, the third of the array, stays empty
    d3d::Sampler* s = point; d3d::View* u = uav;
    d3d::setSamplers(l, Stage::Compute, 9, 1, &s);
    d3d::setStorage(l, true, 0, 1, &u);
    d3d::dispatch(l, 1, 1, 1);
    CHECK(run(l));
    const std::vector<float> o = read<float>(out.p);
    const float want[] = {11, 23, 30 + 8 + 1, 50 + 4 + 2, 60, 65, 71, 80, 81, 0};
    for (int i = 0; i < 10; ++i) CHECK_NEAR(o[i], want[i], 0);
}

// Slots with nothing in them read as zero.
TEST_CASE(empty_slots) {
    Shader cs(SHADER(Compute, empty_comp, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1), bind(BindingType::Texture, 1, 2, 0, Dim::Cube), bind(BindingType::Texture, 4, 8, 0, Dim::Tex2DArray, Numeric::Uint),
        bind(BindingType::TexelBuffer, 2, 3, 0, Dim::Buffer, Numeric::Sint), bind(BindingType::RawBuffer, 3, 4, 0, Dim::Buffer), bind(BindingType::StorageTexture, 0, 5), bind(BindingType::Sampler, 0, 6),
        bind(BindingType::StorageBuffer, 1, 7, 0, Dim::Buffer)}));
    CHECK(cs != nullptr);
    Buffer out(buffer_of(std::vector<Vec4>(6, {3, 3, 3, 3}), BufferUse::Storage));
    View uav(view(out, ViewKind::Storage));
    List l(d3d::createCommandList("empty"));
    d3d::begin(l);
    d3d::setShader(l, Stage::Compute, cs);
    d3d::View* u = uav;
    d3d::setStorage(l, true, 1, 1, &u);
    d3d::dispatch(l, 1, 1, 1);
    CHECK(run(l));
    const std::vector<Vec4> o = read<Vec4>(out.p);
    for (int i = 0; i < 5; ++i) CHECK((o[i] == Vec4{0, 0, 0, 0}));
    CHECK((o[5] == Vec4{7, 7, 7, 7}));
}

// With robust buffers a read past the end is zero.
TEST_CASE(past_the_end) {
    if (!(d3d::getCaps().features & Feature::RobustBuffers) || d3d::getCaps().maxConstantBufferSize < 65536) { std::printf("  not asked for: skipped\n"); return; }
    std::vector<d3d::Binding> table;
    for (uint32_t i = 0; i < 14; ++i) table.push_back(bind(BindingType::ConstantBuffer, uint8_t(i), i));
    Shader ps(shader(Stage::Pixel, constants_frag, sizeof(constants_frag), table, "constants"));
    Buffer b(buffer_of(std::vector<Vec4>(4096, {5, 5, 5, 5}), BufferUse::Constant));
    Scene s;
    Texture out(target(Format::RGBA32Float, 14, 4));
    View rt(view(out, ViewKind::Color));
    s.begin({rt}, nullptr, 14, 4);
    d3d::setShader(s.list, Stage::Pixel, ps);
    d3d::setConstantBuffer(s.list, Stage::Pixel, 0, b, 0, 4096);                    // 256 vectors: the first row reads inside, the others past the end
    s.rect(kFull);
    CHECK(run(s.list));
    const std::vector<Vec4> px = read<Vec4>(out);
    CHECK((px[0] == Vec4{5, 5, 5, 5}));
    for (uint32_t y = 1; y < 4; ++y) CHECK((px[y * 14] == Vec4{0, 0, 0, 0}));
    CHECK((px[1] == Vec4{0, 0, 0, 0}));                                             // an empty slot
}

// What createShader refuses, with a reason.
TEST_CASE(refused_shaders) {
    callback().quiet = true;
    const char* error = nullptr;
    auto refused = [&](d3d::Shader* p, const char* part) {
        CHECK(p == nullptr);
        if (p) d3d::destroy(p);
        if (!std::strstr(error, part)) { CHECK(!"another reason expected"); std::printf("  \"%s\", not \"%s\"\n", error, part); }
    };
    const uint32_t junk[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    refused(shader(Stage::Pixel, junk, sizeof(junk), {}, "junk", &error), "not a SPIR-V");
    refused(shader(Stage::Pixel, color_frag, sizeof(color_frag) - 8, {bind(BindingType::ConstantBuffer, 0, 0)}, "cut", &error), "cut at its end");
    refused(shader(Stage::Pixel, color_frag, sizeof(color_frag) - 12, {bind(BindingType::ConstantBuffer, 0, 0)}, "cut", &error), "cut at");
    refused(shader(Stage::Vertex, color_frag, sizeof(color_frag), {bind(BindingType::ConstantBuffer, 0, 0)}, "stage", &error), "no entry point");
    refused(shader(Stage::Pixel, color_frag, sizeof(color_frag), {}, "missing", &error), "not in the table");
    refused(shader(Stage::Pixel, color_frag, sizeof(color_frag), {bind(BindingType::Texture, 0, 0)}, "type", &error), "uniform block");
    refused(shader(Stage::Pixel, color_frag, sizeof(color_frag), {bind(BindingType::ConstantBuffer, 16, 0)}, "slot", &error), "no such slot");
    refused(shader(Stage::Pixel, fetch_u_frag, sizeof(fetch_u_frag), {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1)}, "numeric", &error), "components of type");
    refused(shader(Stage::Pixel, color_frag, sizeof(color_frag), {bind(BindingType::ConstantStorage, 0, 0)}, "storage", &error), "uniform block");
    if (d3d::getCaps().maxTexturesPerStage < 40) {
        std::vector<d3d::Binding> table;
        for (uint32_t i = 0; i < 40; ++i) table.push_back(bind(BindingType::Texture, uint8_t(i), i, 1));
        refused(shader(Stage::Pixel, many_frag, sizeof(many_frag), table, "many", &error), "textures, this GPU has");
    }
    refused(shader(Stage::Hull, color_frag, sizeof(color_frag), {}, "hull", &error), "hull");
    callback().quiet = false;
}

static void cases() {
    RUN(sparse_slots);
    RUN(sixteen_samplers);
    RUN(constant_buffers);
    RUN(constants_as_storage);
    RUN(constants_of_many_draws);
    RUN(sets_are_used_again);
    RUN(compute_storage);
    RUN(geometry_shader);
    RUN(texture_shapes);
    RUN(empty_slots);
    RUN(past_the_end);
    RUN(refused_shaders);
}
D3D_TEST_MAIN(cases)
