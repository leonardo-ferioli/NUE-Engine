// What a phone's GPU pays for: which passes there are, what they load and store, and resolving with the pass (TargetActions, "Render passes" in nue_d3d.h).
#include "d3d_test.h"

namespace {

const Vec4 kLeft = {-1, -1, 0, 1}, kRight = {0, -1, 1, 1};
const Vec4 kRed = {1, 0, 0, 1}, kGreen = {0, 1, 0, 1}, kBlue = {0, 0, 1, 1};
constexpr uint32_t R = 0xff0000ffu, G = 0xff00ff00u, B = 0xffff0000u;

template <class T, class F> int differ(const std::vector<T>& px, uint32_t w, F f) {
    int wrong = 0;
    for (uint32_t i = 0; i < px.size(); ++i) wrong += !(px[i] == T(f(i % w, i / w)));
    return wrong;
}

struct Count { uint64_t passes, loads, stores, lost; bool operator==(const Count& o) const { return passes == o.passes && loads == o.loads && stores == o.stores && lost == o.lost; } };
Count now() { d3d::Stats s; d3d::getStats(&s); return {s.renderPasses, s.targetLoads, s.targetStores, s.targetsLost}; }

// The passes that `record` made: compares them with `want` and says what they were when they are others.
template <class F> void expect(const char* what, const Count& want, F record) {
    const Count a = now();
    record();
    const Count b = now(), got = {b.passes - a.passes, b.loads - a.loads, b.stores - a.stores, b.lost - a.lost};
    CHECK(got == want);
    if (!(got == want)) std::printf("  %s: %d passes, %d loads, %d stores, %d lost\n", what, int(got.passes), int(got.loads), int(got.stores), int(got.lost));
}

void clear_to(d3d::TargetActions::Color& c, const Vec4& v) { c.load = d3d::LoadAction::Clear; std::memcpy(c.clear, &v, sizeof(v)); }

struct Targets {
    Texture color{target(Format::RGBA8Unorm, 8, 8)}, depth{target(Format::D32S8, 8, 8)};
    View cv{view(color, ViewKind::Color)}, dv{view(depth, ViewKind::Depth)};
};

}  // namespace

// Cleared at the start, depth thrown away at the end: nothing is loaded and one target stored. Without actions: as Direct3D has it.
TEST_CASE(load_and_store) {
    Targets t;
    d3d::View* cv = t.cv;
    expect("plain", {1, 2, 2, 0}, [&] {
        Scene s;
        s.begin({cv}, t.dv, 8, 8);
        s.rect(kLeft, kRed);
        CHECK(run(s.list));
    });
    d3d::TargetActions a;
    clear_to(a.color[0], kBlue);
    a.depthLoad = a.stencilLoad = d3d::LoadAction::Clear;
    a.depthStore = a.stencilStore = d3d::StoreAction::Discard;
    expect("actions", {1, 0, 1, 0}, [&] {
        Scene s;
        s.begin({}, nullptr, 8, 8);
        d3d::setTargets(s.list, 1, &cv, t.dv, &a);
        s.rect(kLeft, kRed, 0.25f);
        s.rect(kFull, kGreen, 0.5f);                                                // behind the first one, before the cleared depth
        CHECK(run(s.list));
    });
    CHECK_EQ(differ(read<uint32_t>(t.color), 8, [](uint32_t x, uint32_t) { return x < 4 ? R : G; }), 0);

    // Everything will be drawn over: not loaded. The stencil is kept and the depth is not.
    a = d3d::TargetActions();
    a.color[0].load = d3d::LoadAction::Discard;
    a.depthLoad = a.stencilLoad = d3d::LoadAction::Clear;
    a.clearDepth = 0.75f; a.clearStencil = 9;
    a.depthStore = d3d::StoreAction::Discard;
    expect("stencil only", {1, 0, 2, 0}, [&] {
        Scene s;
        s.begin({}, nullptr, 8, 8);
        d3d::setTargets(s.list, 1, &cv, t.dv, &a);
        s.rect(kFull, kGreen);
        CHECK(run(s.list));
    });
    CHECK_EQ(differ(read<uint32_t>(t.color), 8, [](uint32_t, uint32_t) { return G; }), 0);
    CHECK_EQ(differ(read_bytes(t.depth, 0, d3d::ClearFlag::Stencil), 8, [](uint32_t, uint32_t) { return 9; }), 0);
}

// The same targets again with a clear: inside of the pass that is open.
TEST_CASE(clear_again) {
    Targets t;
    d3d::View* cv = t.cv;
    d3d::TargetActions a;
    clear_to(a.color[0], kBlue);
    expect("again", {1, 0, 1, 0}, [&] {
        Scene s;
        s.begin({}, nullptr, 8, 8);
        d3d::setTargets(s.list, 1, &cv, nullptr, &a);
        s.rect(kFull, kRed);
        d3d::setTargets(s.list, 1, &cv, nullptr, &a);
        s.rect(kRight, kGreen);
        CHECK(run(s.list));
    });
    CHECK_EQ(differ(read<uint32_t>(t.color), 8, [](uint32_t x, uint32_t) { return x < 4 ? B : G; }), 0);
}

// Samples that never leave the tile: resolved when the pass ends, next to a target that is not.
TEST_CASE(resolve_with_the_pass) {
    if (!(d3d::getCaps().colorSampleCounts & 4)) { std::printf("  no 4 samples: skipped\n"); return; }
    Texture ms(target(Format::RGBA8Unorm, 8, 8, 1, 4)), other(target(Format::RGBA8Unorm, 8, 8, 1, 4)), out(target(Format::RGBA8Unorm, 8, 8)), ref(target(Format::RGBA8Unorm, 8, 8));
    View mv(view(ms, ViewKind::Color, Dim::Tex2DMS)), ov(view(other, ViewKind::Color, Dim::Tex2DMS)), rv(view(out, ViewKind::Color));
    d3d::View* two[2] = {ov, mv};
    const Vec4 part = {-1, -1, 0.125f, 1};                                          // ends in the middle of pixel 4
    d3d::TargetActions a;
    clear_to(a.color[0], kBlue);
    clear_to(a.color[1], kBlue);
    a.color[1].store = d3d::StoreAction::Discard;
    a.color[1].resolve = rv;
    Shader ps(SHADER(Pixel, colors8_frag, {bind(BindingType::ConstantBuffer, 0, 0)}));
    const Vec4 c[8] = {kGreen, kRed};
    expect("resolve", {1, 0, 2, 0}, [&] {
        Scene s;
        s.begin({}, nullptr, 8, 8);
        d3d::setTargets(s.list, 2, two, nullptr, &a);
        d3d::setShader(s.list, Stage::Pixel, ps);
        constants(s.list, Stage::Pixel, 0, c, sizeof(c));
        s.rect(part);
        CHECK(run(s.list));
    });
    const std::vector<uint32_t> px = read<uint32_t>(out);
    CHECK_EQ(px[3], R);
    CHECK_EQ(px[5], B);
    CHECK_NEAR(px[4] & 0xff, 127.5, 1);

    // The command does the same with the samples stored.
    a.color[1].store = d3d::StoreAction::Store;
    a.color[1].resolve = nullptr;
    Scene s;
    s.begin({}, nullptr, 8, 8);
    d3d::setTargets(s.list, 2, two, nullptr, &a);
    d3d::setShader(s.list, Stage::Pixel, ps);
    constants(s.list, Stage::Pixel, 0, c, sizeof(c));
    s.rect(part);
    d3d::resolve(s.list, ref, 0, ms, 0);
    CHECK(run(s.list));
    CHECK(read<uint32_t>(ref) == px);
}

// A pass that is cut in two with a resolve and samples that are stored: the last one has everything. And the picture is read right after.
TEST_CASE(resolve_twice_and_read) {
    if (!(d3d::getCaps().colorSampleCounts & 4)) { std::printf("  no 4 samples: skipped\n"); return; }
    Texture ms(target(Format::RGBA8Unorm, 8, 8, 1, 4)), out(target(Format::RGBA8Unorm, 8, 8)), shown(target(Format::RGBA8Unorm, 8, 8));
    View mv(view(ms, ViewKind::Color, Dim::Tex2DMS)), rv(view(out, ViewKind::Color)), in(view(out, ViewKind::Sampled)), sv(view(shown, ViewKind::Color));
    Shader fetch(SHADER(Pixel, fetch_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1)}));
    Buffer b(buffer(256, BufferUse::Vertex));
    d3d::View* one = mv; d3d::View* tex = in; d3d::View* show = sv;
    d3d::TargetActions a;
    clear_to(a.color[0], kBlue);
    a.color[0].resolve = rv;
    const IVec4 at = {0, 0, 0, 0};
    expect("twice", {3, 2, 5, 0}, [&] {                                             // the second pass loads the samples, the third the target that nobody cleared
        Scene s;
        s.begin({}, nullptr, 8, 8);
        d3d::setTextures(s.list, Stage::Pixel, 0, 1, &tex);
        d3d::setTargets(s.list, 1, &one, nullptr, &a);
        s.rect(kLeft, kRed);
        d3d::copyBuffer(s.list, b, 0, b, 128, 64);
        s.rect(kRight, kGreen);
        d3d::setShader(s.list, Stage::Pixel, fetch);                                // while it is the pass's resolve target it reads as empty
        constants(s.list, Stage::Pixel, 0, &at, sizeof(at));
        s.rect({0, 0, 1, 1});
        d3d::setTargets(s.list, 1, &show, nullptr);
        s.rect(kFull);
        CHECK(run(s.list));
    });
    CHECK_EQ(differ(read<uint32_t>(shown), 8, [](uint32_t x, uint32_t y) { return x < 4 ? R : y < 4 ? 0u : G; }), 0);
}

// Thrown away and then needed: counted.
TEST_CASE(lost_targets) {
    Targets t;
    Buffer b(buffer(256, BufferUse::Vertex));
    d3d::View* cv = t.cv;
    d3d::TargetActions a;
    clear_to(a.color[0], kBlue);
    a.depthLoad = d3d::LoadAction::Clear;
    a.depthStore = a.stencilStore = d3d::StoreAction::Discard;
    a.stencilLoad = d3d::LoadAction::Discard;
    callback().quiet = true;
    expect("lost", {2, 1, 2, 2}, [&] {                                              // depth and stencil
        Scene s;
        s.begin({}, nullptr, 8, 8);
        d3d::setTargets(s.list, 1, &cv, t.dv, &a);
        s.rect(kLeft, kRed);
        d3d::copyBuffer(s.list, b, 0, b, 128, 64);
        s.rect(kRight, kGreen);
        CHECK(run(s.list));
    });
    callback().quiet = false;
    expect("cleared again", {2, 1, 2, 0}, [&] {
        Scene s;
        s.begin({}, nullptr, 8, 8);
        d3d::setTargets(s.list, 1, &cv, t.dv, &a);
        s.rect(kLeft, kRed);
        d3d::copyBuffer(s.list, b, 0, b, 128, 64);
        d3d::clearDepth(s.list, t.dv, d3d::ClearFlag::Depth | d3d::ClearFlag::Stencil, 1, 0);
        s.rect(kRight, kGreen);
        CHECK(run(s.list));
    });
    CHECK_EQ(differ(read<uint32_t>(t.color), 8, [](uint32_t x, uint32_t) { return x < 4 ? R : G; }), 0);
}

// The list at the top of nue_d3d.h: what goes on in one pass, and what ends it.
TEST_CASE(what_ends_a_pass) {
    Targets t;
    d3d::View* cv = t.cv;
    Texture tex(texture_with(Format::RGBA8Unorm, 1, 1, &G));
    View tv(view(tex, ViewKind::Sampled));
    Buffer used(buffer(256, BufferUse::Constant)), unused(buffer(256, BufferUse::Constant)), mapped(buffer(256, BufferUse::Constant, nullptr, d3d::Memory::Upload));
    Shader fetch(SHADER(Pixel, fetch_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, 0, 1)}));
    Shader step(SHADER(Compute, step_comp, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::StorageBuffer, 0, 1, 0, Dim::Buffer)}));
    CHECK(fetch && step);
    Query q(d3d::createQuery(d3d::QueryType::Occlusion));
    d3d::View* first = tv;
    const float blue[4] = {0, 0, 1, 1};
    const auto pass = [&](const char* what, uint64_t passes, auto&& between) {
        expect(what, {passes, passes - 1, passes, 0}, [&] {
            d3d::TargetActions a;
            a.color[0].load = d3d::LoadAction::Clear;
            Scene s;
            s.begin({}, nullptr, 8, 8);
            d3d::updateBuffer(s.list, used, 0, 16, &kRed);
            d3d::setTargets(s.list, 1, &cv, nullptr, &a);
            d3d::setConstantBuffer(s.list, Stage::Pixel, 0, used);
            s.rect(kLeft);
            between(s);
            s.rect(kRight, kGreen);
            CHECK(run(s.list));
        });
    };
    pass("nothing", 1, [&](Scene&) {});
    pass("state", 1, [&](Scene& s) {
        const IVec4 at = {0, 0, 0, 0};
        d3d::setShader(s.list, Stage::Pixel, fetch);
        d3d::setTextures(s.list, Stage::Pixel, 0, 1, &first);                       // read for the first time
        constants(s.list, Stage::Pixel, 0, &at, sizeof(at));
        s.rect(kLeft);
        d3d::setShader(s.list, Stage::Pixel, s.color);
        const d3d::Viewport vp = {0, 0, 4, 4, 0, 1};
        d3d::setViewports(s.list, 1, &vp);
        s.rect(kLeft, kBlue);
    });
    pass("clear", 1, [&](Scene& s) { d3d::clearColor(s.list, cv, blue); });
    pass("query and marker", 1, [&](Scene& s) {
        d3d::beginMarker(s.list, "m");
        d3d::beginQuery(s.list, q);
        s.rect(kLeft, kBlue);
        d3d::endQuery(s.list, q);
        d3d::endMarker(s.list);
    });
    pass("new constants", 1, [&](Scene& s) {
        d3d::updateBuffer(s.list, unused, 0, 16, &kBlue);                           // this list has not used it: goes before the list
        d3d::setConstantBuffer(s.list, Stage::Pixel, 0, unused);
        s.rect(kLeft);
        for (int i = 0; i < 3; ++i) {
            std::memcpy(d3d::mapDiscard(s.list, mapped), &kBlue, 16);
            d3d::setConstantBuffer(s.list, Stage::Pixel, 0, mapped);
            s.rect(kLeft);
        }
    });
    pass("update of a used buffer", 2, [&](Scene& s) { d3d::updateBuffer(s.list, used, 0, 16, &kBlue); });
    pass("dispatch", 2, [&](Scene& s) { d3d::setShader(s.list, Stage::Compute, step); d3d::dispatch(s.list, 1, 1, 1); });
    pass("copy", 2, [&](Scene& s) { d3d::copyBuffer(s.list, unused, 0, used, 0, 16); });
    CHECK_EQ(differ(read<uint32_t>(t.color), 8, [](uint32_t x, uint32_t) { return x < 4 ? R : G; }), 0);
}

// A resolve view that does not fit is left out, with a message.
TEST_CASE(wrong_resolve) {
    Targets t;
    d3d::View* cv = t.cv;
    d3d::TargetActions a;
    clear_to(a.color[0], kBlue);
    a.color[0].resolve = t.cv;                                                      // one sample into itself
    callback().quiet = true;
    const int before = callback().messages;
    Scene s;
    s.begin({}, nullptr, 8, 8);
    d3d::setTargets(s.list, 1, &cv, nullptr, &a);
    CHECK(callback().messages > before);
    callback().quiet = false;
    s.rect(kRight, kGreen);
    CHECK(run(s.list));
    CHECK_EQ(differ(read<uint32_t>(t.color), 8, [](uint32_t x, uint32_t) { return x < 4 ? B : G; }), 0);
}

static void cases() {
    RUN(load_and_store);
    RUN(clear_again);
    RUN(resolve_with_the_pass);
    RUN(resolve_twice_and_read);
    RUN(lost_targets);
    RUN(what_ends_a_pass);
    RUN(wrong_resolve);
}
D3D_TEST_MAIN(cases)
