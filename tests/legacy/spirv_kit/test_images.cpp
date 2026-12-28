// What a shader asks of its textures, and what it does with the answer.
#include "kit.hpp"

using namespace kit;

enum Dim : uint32_t { k1D = 0, k2D = 1, k3D = 2, kCube = 3, kBuffer = 5 };
struct Kind { uint32_t dim = k2D; bool depth = false, arrayed = false, multisampled = false, storage = false; char number = 'f'; };

// A shader with an image at binding 2, together with its sampler or not.
struct Textured {
    Shader s;
    Kind kind;
    Id number, texel, image;
    explicit Textured(Kind k = {}, uint32_t model = kFragment) : s(model), kind(k), number(s.scalar(k.number)), texel(s.t_vec(number, 4)),
        image(s.type(OpTypeImage, {number, k.dim, k.depth, k.arrayed, k.multisampled, k.storage ? 2u : 1u, k.storage ? 1u : 0u})) {}    // format: Rgba32f, or not known

    Id variable(Id type, uint32_t binding) {
        const Id v = s.global(UniformConstant, type);
        s.decorate(v, {DecDescriptorSet, 0});
        s.decorate(v, {DecBinding, binding});
        return v;
    }
    Id combined() { const Id t = s.type(OpTypeSampledImage, {image}); return s.load(t, variable(t, 2)); }
    Id alone() { return s.load(image, variable(image, 2)); }
    Value like() const { return {kind.number, Words(4)}; }
    // Reads a texel with one instruction, runs, and returns the request that the function got.
    SampleRequest ask(uint32_t op, const Words& operands, Invocation& io, const Value& wanted) {
        const bool one = kind.depth && op != OpImageDrefGather;
        s.give(0, s.op_id(op, one ? number : texel, operands), one ? Value{kind.number, Words(1)} : like());
        SampleRequest seen;
        uint32_t times = 0;
        if (!io.sample) io.sample = [&](const SampleRequest& r) { seen = r; ++times; return Vec4{0.25f, 0.5f, 0.75f, 1}; };
        CHECK(run(s.done(), io));
        CHECK(times == 1);
        CHECK(same(wanted, io.outputs[0], isa::op_name(op)));
        io.sample = nullptr;                                          // it names variables of this function
        return seen;
    }
};
static const Value kTexel = F(0.25, 0.5, 0.75, 1);

TEST_CASE(implicit_level) {
    Textured t;
    Invocation io;
    const SampleRequest r = t.ask(OpImageSampleImplicitLod, {t.combined(), t.s.make(F(0.25, 0.75)), IoBias | IoConstOffset, t.s.f32(1.5f), t.s.make(I(-1, 2))}, io, kTexel);
    CHECK_EQ(r.texture, 2u);
    CHECK_EQ(r.sampler, 2u);
    CHECK(r.at == (Vec4{0.25f, 0.75f, 0, 0}) && r.bias == 1.5f && !r.has_lod && !r.has_gradient && !r.compare && !r.fetch && !r.gather && !r.storage);
    CHECK(r.offset == (std::array<int32_t, 3>{-1, 2, 0}) && r.dimension == k2D && !r.arrayed);
}

TEST_CASE(level_and_gradient) {
    Textured t({k2D}, kVertex);                                       // an explicit level is for every kind of shader
    Invocation io;
    CHECK(t.ask(OpImageSampleExplicitLod, {t.combined(), t.s.make(F(1, 2)), IoLod, t.s.f32(3.5f)}, io, kTexel).lod == 3.5f);
    Textured u({k3D});
    const SampleRequest r = u.ask(OpImageSampleExplicitLod, {u.combined(), u.s.make(F(1, 2, 3)), IoGrad, u.s.make(F(4, 5, 6)), u.s.make(F(7, 8, 9))}, io, kTexel);
    CHECK(r.has_gradient && !r.has_lod && r.dx == (Vec4{4, 5, 6, 0}) && r.dy == (Vec4{7, 8, 9, 0}) && r.at == (Vec4{1, 2, 3, 0}) && r.dimension == k3D);
}

TEST_CASE(comparisons_and_layers) {
    Textured t({k2D, true, true});
    Invocation io;
    const SampleRequest r = t.ask(OpImageSampleDrefImplicitLod, {t.combined(), t.s.make(F(0.5, 0.25, 7)), t.s.f32(0.125f)}, io, F(0.25));
    CHECK(r.compare && r.reference == 0.125f && r.arrayed && r.at == (Vec4{0.5f, 0.25f, 7, 0}));
    Textured u({k2D, true});
    const SampleRequest q = u.ask(OpImageSampleDrefExplicitLod, {u.combined(), u.s.make(F(0.5, 0.25)), u.s.f32(0.125f), IoLod, u.s.f32(0)}, io, F(0.25));
    CHECK(q.compare && q.has_lod && q.lod == 0);
}

// The last coordinate divides the others, and the reference.
TEST_CASE(projections) {
    Invocation io;
    Textured a;
    CHECK(a.ask(OpImageSampleProjImplicitLod, {a.combined(), a.s.make(F(1, 2, 4))}, io, kTexel).at == (Vec4{0.25f, 0.5f, 0, 0}));
    Textured b;
    CHECK(b.ask(OpImageSampleProjExplicitLod, {b.combined(), b.s.make(F(1, 2, 4)), IoLod, b.s.f32(1)}, io, kTexel).at == (Vec4{0.25f, 0.5f, 0, 0}));
    Textured c({k2D, true});
    const SampleRequest r = c.ask(OpImageSampleProjDrefImplicitLod, {c.combined(), c.s.make(F(1, 2, 4)), c.s.f32(2)}, io, F(0.25));
    CHECK(r.at == (Vec4{0.25f, 0.5f, 0, 0}) && r.reference == 0.5f);
    Textured d({k2D, true});
    CHECK(d.ask(OpImageSampleProjDrefExplicitLod, {d.combined(), d.s.make(F(1, 2, 4)), d.s.f32(2), IoLod, d.s.f32(1)}, io, F(0.25)).reference == 0.5f);
}

// An image and a sampler that come from different bindings, and one of an array of images that the shader chooses.
TEST_CASE(separate_images) {
    Textured t;
    Shader& s = t.s;
    const Id sampler = s.type(OpTypeSampler, {}), images = s.t_array(t.image, 4), samplers = s.t_array(sampler, 2), i = s.input(1, s.t_int(), true);
    const Id image = s.load(t.image, s.at(UniformConstant, t.image, t.variable(images, 5), {i}));
    const Id reads = s.load(sampler, s.at(UniformConstant, sampler, t.variable(samplers, 9), {s.u32(1)}));
    const Id both = s.op_id(OpSampledImage, s.type(OpTypeSampledImage, {t.image}), {image, reads});
    Invocation io;
    io.inputs[1] = words(3);
    const SampleRequest r = t.ask(OpImageSampleImplicitLod, {both, s.make(F(0, 0))}, io, kTexel);
    CHECK_EQ(r.texture, 5u);
    CHECK_EQ(r.texture_index, 3u);
    CHECK_EQ(r.sampler, 9u);
    CHECK_EQ(r.sampler_index, 1u);
}

TEST_CASE(fetches) {
    Invocation io;
    Textured t({k2D, false, true});
    const SampleRequest r = t.ask(OpImageFetch, {t.s.op_id(OpImage, t.image, {t.combined()}), t.s.make(I(10, 20, 3)), IoLod, t.s.i32(2)}, io, kTexel);
    CHECK(r.fetch && r.at == (Vec4{10, 20, 3, 0}) && r.lod == 2 && r.has_lod && r.arrayed);
    Textured many({k2D, false, false, true});
    CHECK_EQ(many.ask(OpImageFetch, {many.alone(), many.s.make(I(1, 2)), IoSample, many.s.i32(3)}, io, kTexel).sample, 3u);
    Textured line({kBuffer});
    line.s.capability(CapSampledBuffer);
    const SampleRequest b = line.ask(OpImageFetch, {line.alone(), line.s.i32(1000)}, io, kTexel);
    CHECK(b.at[0] == 1000 && b.dimension == kBuffer);
}

// Textures of integers have a function of their own; without it the floats of the other are made whole.
TEST_CASE(integers) {
    Textured t({k2D, false, false, false, false, 'i'});
    t.s.give(0, t.s.op_id(OpImageFetch, t.texel, {t.alone(), t.s.make(I(1, 2))}), t.like());
    const Words module = t.s.done();
    Invocation io;
    CHECK(run(module, io) && same(I(0, 0, 0, 0), io.outputs[0], "without a function"));
    io.sample = [](const SampleRequest& r) { return Vec4{r.at[0], -2.9f, 1e20f, r.at[1]}; };
    CHECK(run(module, io) && same(I(1, -2, 0x7fffffff, 2), io.outputs[0], "from floats"));
    io.sample_integers = [](const SampleRequest&) { return words(16777217, -1, 0, 5); };
    CHECK(run(module, io) && same(I(16777217, -1, 0, 5), io.outputs[0], "from integers"));
}

TEST_CASE(gathers) {
    Invocation io;
    Textured t;
    const SampleRequest r = t.ask(OpImageGather, {t.combined(), t.s.make(F(0.5, 0.5)), t.s.u32(2)}, io, kTexel);
    CHECK(r.gather && r.component == 2 && !r.compare);
    Textured d({k2D, true});
    const SampleRequest q = d.ask(OpImageDrefGather, {d.combined(), d.s.make(F(0.5, 0.5)), d.s.f32(0.25f)}, io, kTexel);
    CHECK(q.gather && q.compare && q.reference == 0.25f);
    // An offset that the shader works out, and four at once: of each gather the last texel, (0,0), is taken.
    Textured o;
    o.s.capability(CapImageGatherExtended);
    const Id offset = o.s.input(1, o.s.t_vec(o.s.t_int(), 2), true);
    io.inputs[1] = words(-3, 4);
    CHECK(o.ask(OpImageGather, {o.combined(), o.s.make(F(0, 0)), o.s.u32(0), IoOffset, offset}, io, kTexel).offset == (std::array<int32_t, 3>{-3, 4, 0}));
    Textured f;
    f.s.capability(CapImageGatherExtended);
    const Id pair = f.s.t_vec(f.s.t_int(), 2);
    const Id four = f.s.constant(OpConstantComposite, f.s.t_array(pair, 4), {f.s.make(I(1, 2)), f.s.make(I(3, 4)), f.s.make(I(5, 6)), f.s.make(I(7, 8))});
    f.s.give(0, f.s.op_id(OpImageGather, f.texel, {f.combined(), f.s.make(F(0, 0)), f.s.u32(1), IoConstOffsets, four}), f.like());
    io.sample = [](const SampleRequest& r) { return Vec4{-1, -1, -1, float(10 * r.offset[0] + r.offset[1])}; };
    CHECK(run(f.s.done(), io) && same(F(12, 34, 56, 78), io.outputs[0], "four offsets"));
}

TEST_CASE(storage_images) {
    Invocation io;
    Textured t({k2D, false, false, false, true}, kFragment);
    const SampleRequest r = t.ask(OpImageRead, {t.alone(), t.s.make(I(6, 7))}, io, kTexel);
    CHECK(r.storage && !r.fetch && r.at == (Vec4{6, 7, 0, 0}));
    Textured w({k3D, false, false, false, true}, kCompute);
    w.s.op(OpImageWrite, {w.alone(), w.s.make(I(1, 2, 3)), w.s.make(F(5, 6, 7, 8))});
    const Words module = w.s.done();
    CHECK(has(failure(module, io), "OpImageWrite: the invocation has no store()"));
    SampleRequest seen;
    Bits4 stored{};
    io.store = [&](const SampleRequest& at, const Bits4& texel) { seen = at; stored = texel; };
    CHECK(run(module, io) && same(F(5, 6, 7, 8), stored, "the texel") && seen.at == (Vec4{1, 2, 3, 0}) && seen.storage && seen.texture == 2);
}

TEST_CASE(sizes) {
    Textured t({k2D, false, true});
    Shader& s = t.s;
    s.capability(CapImageQuery);
    const Id image = t.alone(), three = s.t_vec(s.t_int(), 3);
    s.give(0, s.op_id(OpImageQuerySizeLod, three, {image, s.i32(2)}), I(0, 0, 0));
    s.give(1, s.op_id(OpImageQueryLevels, s.t_int(), {image}), I(0));
    const Words module = s.done();
    Invocation io;
    CHECK(has(failure(module, io), "does not say how large the image of binding 2 is"));
    io.images[2] = {256, 6, 1, 5, 9, 1};
    CHECK(run(module, io) && same(I(64, 1, 5), io.outputs[0], "size at level 2") && same(I(9), io.outputs[1], "levels"));
    Textured m({k2D, false, false, true});
    m.s.capability(CapImageQuery);
    const Id many = m.alone();
    m.s.give(0, m.s.op_id(OpImageQuerySize, m.s.t_vec(m.s.t_int(), 2), {many}), I(0, 0));
    m.s.give(1, m.s.op_id(OpImageQuerySamples, m.s.t_int(), {many}), I(0));
    io.images[2] = {640, 480, 1, 1, 1, 4};
    CHECK(run(m.s.done(), io) && same(I(640, 480), io.outputs[0], "size") && same(I(4), io.outputs[1], "samples"));
}

TEST_CASE(what_is_not_known) {
    Textured t;
    t.s.capability(42);                                               // MinLod
    t.s.give(0, t.s.op_id(OpImageSampleImplicitLod, t.texel, {t.combined(), t.s.make(F(0, 0)), IoMinLod, t.s.f32(1)}), t.like());
    Invocation io;
    CHECK(has(failure(t.s.done(), io), "OpImageSampleImplicitLod: MinLod is not known to the evaluator"));
    Textured c({kCube});
    c.s.capability(CapImageQuery);
    c.s.give(0, c.s.op_id(OpImageQueryLod, c.s.t_vec(c.s.t_float(), 2), {c.combined(), c.s.make(F(0, 0, 1))}), F(0, 0));
    io.images[2] = {};
    CHECK(has(failure(c.s.done(), io), "OpImageQueryLod: of a cube is not known to the evaluator"));
}

TEST_MAIN_BEGIN
RUN(implicit_level);
RUN(level_and_gradient);
RUN(comparisons_and_layers);
RUN(projections);
RUN(separate_images);
RUN(fetches);
RUN(integers);
RUN(gathers);
RUN(storage_images);
RUN(sizes);
RUN(what_is_not_known);
TEST_MAIN_END
