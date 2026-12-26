// Items 4 and 5 of docs/NUE_BGFX.md: input layouts and every kind of draw. The vertex shader writes one point per vertex (x) and instance (y) with the attribute that `pick` names.
#include "d3d_test.h"

namespace {

enum Pick : uint32_t { kColor = 16, kNumbers = 17, kPacked = 18, kMissing = 19, kIndex = 20 };

struct Input {
    static constexpr uint32_t W = 8, H = 8;
    const bool few = d3d::getCaps().maxVertexElements < 26;
    Shader vs{few ? SHADER(Vertex, input16_vert, {bind(BindingType::ConstantBuffer, 0, 0)}) : SHADER(Vertex, input_vert, {bind(BindingType::ConstantBuffer, 0, 0)})};
    Shader ps{SHADER(Pixel, pass_frag, {})};
    Texture out{target(Format::RGBA32Float, W, H)};
    View rt{view(out, ViewKind::Color)};
    List list{d3d::createCommandList("input")};

    // `draws` binds the vertex data and draws; the picture comes back, -1 where no point fell.
    template <class F> std::vector<Vec4> show(uint32_t pick, d3d::InputLayout* layout, F draws) {
        d3d::begin(list);
        d3d::View* c = rt;
        const float none[4] = {-1, -1, -1, -1};
        d3d::clearColor(list, rt, none);
        d3d::setTargets(list, 1, &c, nullptr);
        const d3d::Viewport vp = {0, 0, W, H, 0, 1};
        d3d::setViewports(list, 1, &vp);
        d3d::setTopology(list, d3d::Topology::PointList);
        d3d::setShader(list, Stage::Vertex, vs);
        d3d::setShader(list, Stage::Pixel, ps);
        d3d::setInputLayout(list, layout);
        struct { Vec4 size; UVec4 pick; } b = {{W, H, 0, 0}, {pick, 0, 0, 0}};
        constants(list, Stage::Vertex, 0, &b, sizeof(b));
        draws(list);
        CHECK(run(list));
        return read<Vec4>(out);
    }
};

d3d::VertexElement element(uint32_t location, Format::Enum format, uint32_t stream, uint32_t offset, bool instance = false, uint32_t rate = 1) {
    d3d::VertexElement e;
    e.location = location; e.format = format; e.stream = stream; e.offset = offset; e.instance = instance; e.stepRate = rate;
    return e;
}
d3d::InputLayout* layout_of(const std::vector<d3d::VertexElement>& e) { return d3d::createInputLayout(e.data(), uint32_t(e.size())); }
void stream(d3d::CommandList* l, uint32_t slot, d3d::Buffer* b, uint32_t stride, uint32_t offset = 0) { d3d::setVertexBuffers(l, slot, 1, &b, &stride, &offset); }

const Vec4 kNone = {-1, -1, -1, -1};

}  // namespace

// One attribute from each of 16 streams, all with their own stride and offset.
TEST_CASE(sixteen_streams) {
    CHECK(d3d::getCaps().maxVertexStreams >= 16);
    Input in;
    CHECK(in.vs && in.ps);
    std::vector<d3d::VertexElement> elements;
    std::vector<Buffer> buffers;
    for (uint32_t i = 0; i < 16; ++i) {
        const uint32_t words = 1 + i % 5;
        std::vector<float> v(i + 8 * words, -7);
        for (uint32_t k = 0; k < 8; ++k) v[i + k * words + words - 1] = float(i * 100 + k);
        buffers.emplace_back(buffer_of(v, BufferUse::Vertex));
        elements.push_back(element(i, Format::R32Float, i, (words - 1) * 4));
    }
    Layout layout(layout_of(elements));
    CHECK(layout != nullptr);
    for (uint32_t i = 0; i < 16; ++i) {
        const std::vector<Vec4> px = in.show(i, layout, [&](d3d::CommandList* l) {
            for (uint32_t k = 0; k < 16; ++k) stream(l, k, buffers[k], (1 + k % 5) * 4, k * 4);
            d3d::draw(l, 8);
        });
        int wrong = 0;
        for (uint32_t k = 0; k < 8; ++k) wrong += px[k].x != float(i * 100 + k);
        CHECK_EQ(wrong, 0);
    }
}

// Packed and small formats, integers, and attributes that the layout does not have or whose stream is empty: zero, as Direct3D.
TEST_CASE(element_formats) {
    Input in;
    if (in.few) {
        std::printf("  only %u attributes: skipped\n", d3d::getCaps().maxVertexElements);
        callback().quiet = true;
        const char* error = nullptr;
        CHECK(shader(Stage::Vertex, input_vert, sizeof(input_vert), {bind(BindingType::ConstantBuffer, 0, 0)}, "input", &error) == nullptr);
        CHECK(std::strstr(error, "location 25") != nullptr);
        callback().quiet = false;
        return;
    }
    struct Vertex { uint8_t rgba[4]; uint16_t numbers[4]; uint32_t packed; int8_t snorm[4]; } v[2] = {
        {{255, 0, 51, 255}, {1, 2, 3, 65535}, 1023u | 0u << 10 | 1023u << 20 | 1u << 30, {127, -127, 0, 127}},
        {{0, 255, 0, 0}, {9, 8, 7, 6}, 0, {0, 0, 0, 0}}};
    Buffer b(buffer(sizeof(v), BufferUse::Vertex, v));
    Layout a(layout_of({element(17, Format::RGBA8Unorm, 3, 0), element(19, Format::RGBA16Uint, 3, 4), element(22, Format::RGB10A2Unorm, 3, 12), element(0, Format::R32Float, 9, 0)}));
    Layout s(layout_of({element(17, Format::BGRA8Unorm, 3, 0), element(22, Format::RGBA8Snorm, 3, 16)}));
    CHECK(a && s);
    auto two = [&](d3d::CommandList* l) { stream(l, 3, b, sizeof(Vertex)); d3d::draw(l, 2); };
    std::vector<Vec4> px = in.show(kColor, a, two);
    CHECK_NEAR(px[0].x, 1, 1e-6); CHECK_NEAR(px[0].z, 0.2, 1e-6); CHECK_NEAR(px[1].y, 1, 1e-6); CHECK_NEAR(px[1].w, 0, 1e-6);
    px = in.show(kNumbers, a, two);
    CHECK((px[0] == Vec4{1, 2, 3, 65535} && px[1] == Vec4{9, 8, 7, 6}));
    px = in.show(kPacked, a, two);
    CHECK_NEAR(px[0].x, 1, 1e-6); CHECK_NEAR(px[0].y, 0, 1e-6); CHECK_NEAR(px[0].z, 1, 1e-6); CHECK_NEAR(px[0].w, 1.0 / 3, 1e-6);
    px = in.show(kMissing, a, two);                                                 // not in the layout
    CHECK((px[0] == Vec4{0, 0, 0, 0}));
    px = in.show(0, a, two);                                                        // stream 9 has no buffer
    CHECK(px[0].x == 0 && px[1].x == 0);
    px = in.show(kColor, s, two);
    CHECK_NEAR(px[0].x, 0.2, 1e-6); CHECK_NEAR(px[0].z, 1, 1e-6);
    px = in.show(kPacked, s, two);
    CHECK_NEAR(px[0].x, 1, 1e-6); CHECK_NEAR(px[0].y, -1, 1e-6); CHECK_NEAR(px[0].z, 0, 1e-6);
}

TEST_CASE(instance_step_rates) {
    Input in;
    std::vector<float> v;
    for (int i = 0; i < 16; ++i) v.push_back(float(10 + i));
    Buffer b(buffer_of(v, BufferUse::Vertex));
    const bool rates = d3d::getCaps().features & Feature::InstanceStepRate;
    for (uint32_t rate : {1u, 2u, 3u, 0u}) {
        if (rate != 1 && !rates) continue;
        Layout l(layout_of({element(0, Format::R32Float, 0, 0, true, rate)}));
        CHECK(l != nullptr);
        for (uint32_t first : {0u, 2u}) {
            if (rate != 1 && first) continue;                                       // Vulkan: with another rate than 1 the first instance has to be 0 on some devices
            const std::vector<Vec4> px = in.show(0, l, [&](d3d::CommandList* c) { stream(c, 0, b, 4); d3d::draw(c, 3, 0, 6, first); });
            int wrong = 0;
            for (uint32_t y = 0; y < 8; ++y) for (uint32_t x = 0; x < 8; ++x) {
                const bool drawn = x < 3 && y >= first && y < first + 6;
                wrong += px[y * 8 + x].x != (drawn ? 10 + float(rate ? y / rate : 0) : -1);
            }
            CHECK_EQ(wrong, 0);
        }
    }
}

// Every draw call shows which vertices and instances it had.
TEST_CASE(draw_kinds) {
    Input in;
    std::vector<float> v;
    for (int i = 0; i < 16; ++i) v.push_back(float(i));
    Buffer vb(buffer_of(v, BufferUse::Vertex));
    Layout layout(layout_of({element(0, Format::R32Float, 0, 0)}));
    const std::vector<uint16_t> i16 = {9, 9, 0, 1, 2, 3, 1, 0};
    const std::vector<uint32_t> i32 = {9, 0, 2, 3};
    Buffer ib16(buffer_of(i16, BufferUse::Index)), ib32(buffer_of(i32, BufferUse::Index));

    // The set of (vertex, instance) pairs that got a point.
    auto expect = [&](const std::vector<Vec4>& px, std::initializer_list<std::pair<uint32_t, uint32_t>> want) {
        std::vector<Vec4> w(64, kNone);
        for (const auto& [x, y] : want) w[y * 8 + x] = {float(x), float(y), 0, 0};
        int wrong = 0;
        for (int i = 0; i < 64; ++i) wrong += !(px[i] == w[i]);
        CHECK_EQ(wrong, 0);
    };
    using L = d3d::CommandList;
    auto bound = [&](L* l, d3d::Buffer* ib, uint32_t offset, bool wide) { stream(l, 0, vb, 4); if (ib) d3d::setIndexBuffer(l, ib, offset, wide); };
    expect(in.show(kIndex, layout, [&](L* l) { bound(l, nullptr, 0, false); d3d::draw(l, 2, 3, 2, 1); }), {{3, 1}, {4, 1}, {3, 2}, {4, 2}});
    expect(in.show(kIndex, layout, [&](L* l) { bound(l, ib16, 4, false); d3d::drawIndexed(l, 3, 1, 4, 1, 5); }), {{5, 5}, {6, 5}, {7, 5}});
    expect(in.show(kIndex, layout, [&](L* l) { bound(l, ib32, 4, true); d3d::drawIndexed(l, 3); }), {{0, 0}, {2, 0}, {3, 0}});
    // The attribute follows the vertex number, base included.
    std::vector<Vec4> px = in.show(0, layout, [&](L* l) { bound(l, ib16, 4, false); d3d::drawIndexed(l, 2, 0, 4); });
    CHECK(px[4].x == 4 && px[5].x == 5 && px[6].x == -1);

    // Indirect: arguments in a buffer, two of them with a stride, and with a count that a buffer has.
    const std::vector<uint32_t> args = {99, 1, 1, 0, 0};
    Buffer ab(buffer_of(args, BufferUse::Indirect));
    expect(in.show(kIndex, layout, [&](L* l) { bound(l, nullptr, 0, false); d3d::drawIndirect(l, ab, 4); }), {{0, 0}});
    const std::vector<uint32_t> two = {1, 1, 0, 0, 77, 2, 1, 5, 3, 77};
    Buffer tb(buffer_of(two, BufferUse::Indirect));
    expect(in.show(kIndex, layout, [&](L* l) { bound(l, nullptr, 0, false); d3d::drawIndirect(l, tb, 0, 2, 20); }), {{0, 0}, {5, 3}, {6, 3}});
    const std::vector<uint32_t> indexed = {3, 1, 1, 2, 4, 1, 1, 0, 0, 0};
    Buffer xb(buffer_of(indexed, BufferUse::Indirect));
    expect(in.show(kIndex, layout, [&](L* l) { bound(l, ib16, 4, false); d3d::drawIndexedIndirect(l, xb, 0, 2); }), {{3, 4}, {4, 4}, {5, 4}, {0, 0}});
    if (d3d::getCaps().features & Feature::IndirectCount) {
        const std::vector<uint32_t> counts = {0, 1};
        Buffer cb(buffer_of(counts, BufferUse::Indirect));
        expect(in.show(kIndex, layout, [&](L* l) { bound(l, nullptr, 0, false); d3d::drawIndirectCount(l, false, tb, 0, cb, 4, 2, 20); }), {{0, 0}});
        expect(in.show(kIndex, layout, [&](L* l) { bound(l, ib16, 4, false); d3d::drawIndirectCount(l, true, xb, 0, cb, 4, 2, 20); }), {{3, 4}, {4, 4}, {5, 4}});
        expect(in.show(kIndex, layout, [&](L* l) { bound(l, nullptr, 0, false); d3d::drawIndirectCount(l, false, tb, 0, cb, 0, 2, 20); }), {});
    }
    // Nothing to draw is nothing drawn.
    expect(in.show(kIndex, layout, [&](L* l) { bound(l, nullptr, 0, false); d3d::draw(l, 0); d3d::draw(l, 3, 0, 0); }), {});
}

// SV_VertexID and SV_InstanceID: the shader takes the base away.
TEST_CASE(numbers_without_the_base) {
    if (!(d3d::getCaps().features & Feature::DrawParameters)) { std::printf("  no draw parameters: skipped\n"); return; }
    Input in;
    Shader vs(SHADER(Vertex, base_vert, {bind(BindingType::ConstantBuffer, 0, 0)}));
    CHECK(vs != nullptr);
    Buffer ib(buffer_of(std::vector<uint16_t>{0, 1, 2}, BufferUse::Index));
    for (int kind = 0; kind < 2; ++kind) {
        const std::vector<Vec4> px = in.show(0, nullptr, [&](d3d::CommandList* l) {
            d3d::setShader(l, Stage::Vertex, vs);
            d3d::setIndexBuffer(l, ib, 0, false);
            if (kind) d3d::drawIndexed(l, 3, 0, 40, 2, 7); else d3d::draw(l, 3, 40, 2, 7);
        });
        CHECK((px[8 + 2] == Vec4{2, 1, 42, 8}));
        CHECK((px[0] == Vec4{0, 0, 40, 7}));
        CHECK((px[3] == kNone));
    }
}

// The GPU writes the arguments, and vertices, that the next commands use.
TEST_CASE(arguments_from_the_gpu) {
    Shader cs(SHADER(Compute, step_comp, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::StorageBuffer, 0, 1, 0, Dim::Buffer)}));
    CHECK(cs != nullptr);
    Input in;
    Layout none(layout_of({}));
    // v = v * 3 + 1: {0, 0, 1, 1} becomes {1, 1, 4, 4}: one vertex, one instance, both from number 4.
    const std::vector<uint32_t> start = {0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    Buffer args(buffer_of(start, BufferUse::Indirect | BufferUse::Storage)), work(buffer_of(start, BufferUse::Storage));
    View av(view(args, ViewKind::Storage)), wv(view(work, ViewKind::Storage));
    const std::vector<Vec4> px = in.show(kIndex, none, [&](d3d::CommandList* l) {
        d3d::setShader(l, Stage::Compute, cs);
        const UVec4 k = {1, 0, 0, 0};
        constants(l, Stage::Compute, 0, &k, sizeof(k));
        d3d::View* v = av;
        d3d::setStorage(l, true, 0, 1, &v);
        d3d::dispatch(l, 1, 1, 1);
        d3d::drawIndirect(l, args, 0);
        v = wv;
        d3d::setStorage(l, true, 0, 1, &v);
        const std::vector<uint32_t> groups = {0, 1, 1, 1};
        d3d::Transient t = d3d::allocTransient(l, 16, 16);
        std::memcpy(t.data, groups.data(), 16);
        d3d::dispatchIndirect(l, t.buffer, t.offset + 4);
        d3d::dispatchIndirect(l, t.buffer, t.offset + 4);
    });
    CHECK((px[4 * 8 + 4] == Vec4{4, 4, 0, 0}));
    CHECK((px[0] == kNone));
    const std::vector<uint32_t> w = read<uint32_t>(work.p);
    CHECK_EQ(w[0], 4u);                                                             // twice, one after the other
    CHECK_EQ(w[2], 13u);
}

static void cases() {
    RUN(sixteen_streams);
    RUN(element_formats);
    RUN(instance_step_rates);
    RUN(draw_kinds);
    RUN(numbers_without_the_base);
    RUN(arguments_from_the_gpu);
}
D3D_TEST_MAIN(cases)
