// Modules that cannot be read: each is refused with the place where the trouble is, and none of them brings the evaluator down.
#include "kit.hpp"

#include <random>

using namespace kit;

// One pixel shader that has something of everything: a buffer, a texture, a loop, a function, a choice.
static Words sample_module() {
    Shader s;
    const Id f = s.t_float(), i32 = s.t_int(), b = s.t_bool(), v4 = s.t_vec(f, 4), m = s.t_mat(v4, 4), array = s.own_type(OpTypeArray, {v4, s.u32(4)}), block = s.own_type(OpTypeStruct, {m, array});
    s.decorate(array, {DecArrayStride, 16});
    s.decorate(block, {DecBlock});
    s.decorate_member(block, 0, {DecOffset, 0});
    s.decorate_member(block, 0, {DecColMajor});
    s.decorate_member(block, 0, {DecMatrixStride, 16});
    s.decorate_member(block, 1, {DecOffset, 64});
    s.name(block, "Uniforms");
    const Id uniforms = s.buffer(Uniform, block, 0), textured = s.type(OpTypeSampledImage, {s.type(OpTypeImage, {f, 1, 0, 0, 0, 1, 0})}), image = s.buffer(UniformConstant, textured, 1);
    const Id at = s.input(0, s.t_vec(f, 2)), colour = s.input(1, v4), twice = s.new_id(), a = s.new_id(), doubled = s.new_id(), first = s.new_id();
    Module::put(s.functions, OpFunction, {v4, twice, 0, s.type(OpTypeFunction, {v4, v4})});
    Module::put(s.functions, OpFunctionParameter, {v4, a});
    Module::put(s.functions, OpLabel, {first});
    Module::put(s.functions, OpFAdd, {v4, doubled, a, a});
    Module::put(s.functions, OpReturnValue, {doubled});
    Module::put(s.functions, OpFunctionEnd, {});
    const Id i = s.local(i32, s.i32(0)), sum = s.local(v4, s.null_of(v4));
    const Id header = s.new_id(), body = s.new_id(), onward = s.new_id(), after = s.new_id(), dark = s.new_id(), end = s.new_id();
    s.go(header);
    s.begin(header);
    s.loop(s.op_id(OpSLessThan, b, {s.load(i32, i), s.i32(4)}), body, after, after, onward);
    s.begin(body);
    const Id part = s.load(v4, s.at(Uniform, v4, uniforms, {s.i32(1), s.load(i32, i)}));
    s.op(OpStore, {sum, s.op_id(OpFAdd, v4, {s.load(v4, sum), s.op_id(OpFunctionCall, v4, {twice, part})})});
    s.go(onward);
    s.begin(onward);
    s.op(OpStore, {i, s.op_id(OpIAdd, i32, {s.load(i32, i), s.i32(1)})});
    s.go(header);
    s.begin(after);
    const Id texel = s.op_id(OpImageSampleImplicitLod, v4, {s.load(textured, image), at, IoBias, s.f32(1)});
    const Id turned = s.op_id(OpMatrixTimesVector, v4, {s.load(m, s.at(Uniform, m, uniforms, {s.i32(0)})), s.op_id(OpFMul, v4, {texel, colour})});
    s.choose(s.op_id(OpFOrdLessThan, b, {s.ext(GLength, f, {turned}), s.f32(0.5f)}), dark, end, end);
    s.begin(dark);
    s.op(OpKill, {});
    s.begin(end);
    s.give(0, s.op_id(OpVectorShuffle, v4, {turned, s.load(v4, sum), 0, 1, 6, 7}), F(0, 0, 0, 0));
    return s.done();
}
static Invocation sample_invocation() {
    Invocation io;
    io.buffers[0].resize(128, std::byte{0x3f});
    io.inputs[0] = floats(0.5f, 0.25f);
    io.inputs[1] = floats(1, 1, 1, 1);
    io.sample = [](const SampleRequest&) { return Vec4{1, 2, 3, 4}; };
    io.step_limit = 5000;
    return io;
}

// The first word of instruction number `which` with this opcode.
static uint32_t place(const Words& m, uint32_t op, uint32_t which = 0) {
    for (uint32_t at = 5; at < m.size(); at += m[at] >> 16) if ((m[at] & 0xffff) == op && !which--) return at;
    std::printf("  there is no %s\n", isa::op_name(op).c_str());
    return 0;
}
static std::string at_word(uint32_t word, const std::string& text) { return "word " + std::to_string(word) + ": " + text; }
static bool refused(const Words& m, const std::string& wanted) {
    const std::string why = refusal(m);
    if (why.empty()) std::printf("  accepted:\n%s", disassemble(m).c_str());
    return !why.empty() && has(why, wanted);
}

TEST_CASE(nothing_is_wrong_with_the_sample) {
    Invocation io = sample_invocation();
    CHECK(run(sample_module(), io));
}

TEST_CASE(headers) {
    const Words good = sample_module();
    CHECK(refused({}, at_word(0, "a module has a header of five words, this one has 0")));
    CHECK(refused({0x07230203, 0x10000, 0, 1}, "this one has 4"));
    const auto with = [&](size_t at, uint32_t v) { Words m = good; m[at] = v; return m; };
    CHECK(refused(with(0, 0x03022307), at_word(0, "the words are in the other byte order")));
    CHECK(refused(with(0, 0x43425844), at_word(0, "no SPIR-V: the first word is not 0x07230203")));
    CHECK(refused(with(1, 0x00020000), at_word(1, "no version between 1.0 and 1.6")));
    CHECK(refused(with(1, 0x00010700), at_word(1, "no version")));
    CHECK(refused(with(3, 0), at_word(3, "the bound of the ids is 0")));
    CHECK(refused(with(3, 0x7fffffff), at_word(3, "the bound of the ids is 2147483647")));
    CHECK(refused(with(4, 1), at_word(4, "the schema is not 0")));
    CHECK(refused(with(3, 5), "is not below the bound, 5"));
}

TEST_CASE(cut_off) {
    const Words good = sample_module();
    Words m = good;
    m.pop_back();                                                      // OpFunctionEnd
    CHECK(refused(m, at_word(uint32_t(m.size()), "the module ends inside function")));
    m.pop_back();                                                      // the last word of OpReturnValue
    CHECK(refused(m, at_word(uint32_t(m.size() - 1), "OpReturnValue goes beyond the end of the module")));
    m = good;
    const uint32_t at = place(good, OpFMul);
    m[at] &= 0xffff;
    CHECK(refused(m, at_word(at, "OpFMul with no words")));
    CHECK(refused(Words(good.begin(), good.begin() + 5), at_word(5, "a module without OpMemoryModel")));
    // Wherever it is cut, it is refused.
    for (size_t n = 0; n < good.size(); ++n) {
        Evaluator e;
        std::string error;
        if (e.load(std::span<const uint32_t>(good).first(n), &error) || !error.starts_with("word ")) { std::printf("  %d words: \"%s\"\n", int(n), error.c_str()); CHECK(false); }
    }
}

TEST_CASE(instructions_that_are_none) {
    const Words good = sample_module();
    const uint32_t at = place(good, OpFMul);
    Words m = good;
    m[at] = 5u << 16 | 9999;
    CHECK(refused(m, at_word(at, "opcode 9999: no instruction of a shader")));
    m = good;
    m[at] = 5u << 16 | OpFNegate;                                      // one operand too many
    CHECK(refused(m, at_word(at, "OpFNegate: more words than operands")));
    m = good;
    m[at] = 5u << 16 | OpSelect;                                       // one too few
    CHECK(refused(m, at_word(at, "OpSelect: too few operands")));
    m = good;
    const uint32_t text = place(good, OpExtInstImport);                // a text that never ends
    for (uint32_t i = text + 2; i < text + (m[text] >> 16); ++i) m[i] = 0x41414141;
    CHECK(refused(m, at_word(text, "OpExtInstImport: a text without an end")));
    m = good;
    m[text + 2] = 0x41414141;
    CHECK(refused(m, "OpExtInstImport: \"AAAA.std.450\" is not known to the evaluator"));
}

TEST_CASE(ids) {
    const Words good = sample_module();
    const uint32_t at = place(good, OpFMul);
    const auto with = [&](uint32_t word, uint32_t v) { Words m = good; m[at + word] = v; return m; };
    CHECK(refused(with(3, 0), at_word(at, "OpFMul: id 0 is not below the bound")));
    CHECK(refused(with(3, good[3]), "is not below the bound, " + std::to_string(good[3])));
    CHECK(refused(with(1, good[at + 3]), "which is no type"));
    CHECK(refused(with(2, good[at + 3]), at_word(at, "OpFMul: %" + std::to_string(good[at + 3]) + " exists already, from word ")));
    CHECK(refused(with(3, good[at + 1]), "OpFMul: operand 1"));                             // a type is no value
    CHECK(refused(with(3, good[at + 2]), "is not defined on every way to here"));           // its own result
    // Types: used before they are there, and there twice.
    Words m = good;
    const uint32_t vector = place(good, OpTypeVector);
    m[vector + 2] = good[3] - 1;
    CHECK(refused(m, at_word(vector, "OpTypeVector: %" + std::to_string(good[3] - 1) + " is used before it is defined")));
    m = good;
    m.insert(m.begin() + vector, {3u << 16 | OpTypeFloat, good[3], 32});
    ++m[3];
    CHECK(refused(m, "OpTypeFloat: the same type as %"));
    m = good;
    const uint32_t number = place(good, OpTypeFloat);
    m[number + 2] = 64;
    CHECK(refused(m, at_word(number, "OpTypeFloat: 64 bits: the evaluator knows numbers of 32 bits")));
}

TEST_CASE(order) {
    const Words good = sample_module();
    Words m = good;
    m.insert(m.end(), {2u << 16 | OpCapability, 1});
    CHECK(refused(m, at_word(uint32_t(good.size()), "OpCapability: stands too late in the module")));
    m = good;
    const uint32_t model = place(good, OpMemoryModel);
    m.insert(m.begin() + model, good.begin() + model, good.begin() + model + 3);
    CHECK(refused(m, "OpMemoryModel: a second one"));
    m = good;
    m[model + 2] = 2;
    CHECK(refused(m, "OpMemoryModel: the memory model is neither GLSL450 nor Vulkan"));
    m = good;
    m[place(good, OpEntryPoint) + 2] = good[3] - 1;                    // it names something else
    CHECK(refused(m, "is no function"));
}

// Blocks that do not end, that begin without a label, that nobody can be told apart.
TEST_CASE(blocks) {
    const auto built = [](auto write) { Shader s; write(s); return s.finish(kFragment); };
    CHECK(refused(built([](Shader&) {}), "OpFunctionEnd: block %"));
    CHECK(refused(built([](Shader& s) { s.op(OpReturn, {}); s.op(OpReturn, {}); }), "OpReturn: after the end of a block, without an OpLabel"));
    CHECK(refused(built([](Shader& s) { s.block(); s.op(OpReturn, {}); }), "OpLabel: block %"));
    CHECK(refused(built([](Shader& s) { s.go(s.t_float()); }), "is no block of this function"));
    CHECK(refused(built([](Shader& s) { s.go(s.new_id()); }), "is no block of this function"));
    CHECK(refused(built([](Shader& s) { s.op(OpSelectionMerge, {s.new_id(), 0}); s.op(OpReturn, {}); }), "OpReturn: between OpSelectionMerge and its branch"));
    CHECK(refused(built([](Shader& s) { const Id t = s.t_ptr(Function, s.t_float()); s.op_id(OpUndef, s.t_float(), {}); s.op_id(OpVariable, t, {Function}); s.op(OpReturn, {}); }),
        "OpVariable: not at the beginning of the function"));
    CHECK(refused(built([](Shader& s) { s.op_id(OpUndef, s.t_float(), {}); s.op_id(OpPhi, s.t_float(), {}); s.op(OpReturn, {}); }), "OpPhi: not at the beginning of its block"));
}

// Every word of a good module made another one: refused or run, but never more than that. The seed is always the same.
TEST_CASE(any_word_may_be_wrong) {
    const Words good = sample_module();
    std::mt19937 random(20261228);
    uint32_t refusals = 0, stops = 0, runs = 0;
    const auto attempt = [&](const Words& m) {
        Evaluator e;
        std::string error;
        if (disassemble(m).empty()) CHECK(false);
        if (!e.load(m, &error)) { ++refusals; if (!error.starts_with("word ")) { std::printf("  \"%s\"\n", error.c_str()); CHECK(false); } return; }
        Invocation io = sample_invocation();
        ++(e.run(io, &error) ? runs : stops);
        std::array<Invocation, 4> quad{sample_invocation(), sample_invocation(), sample_invocation(), sample_invocation()};
        e.run_quad(quad, &error);
    };
    for (size_t at = 0; at < good.size(); ++at) {
        for (const uint32_t v : {0u, 1u, 0xffffffffu, good[at] ^ 1, good[at] + 1, good[at] - 1, good[at] ^ 0x10000u, uint32_t(random()) % good[3]}) {
            Words m = good;
            m[at] = v;
            attempt(m);
        }
    }
    for (int turn = 0; turn < 2000; ++turn) {                          // several at once, among them words that stand elsewhere in the module
        Words m = good;
        for (int n = 0; n < 1 + turn % 4; ++n) m[5 + random() % (m.size() - 5)] = m[random() % m.size()];
        attempt(m);
    }
    std::printf("  %u refused, %u stopped on their way, %u ran to their end\n", unsigned(refusals), unsigned(stops), unsigned(runs));
    CHECK(refusals > 1000 && runs > 100);
}

TEST_MAIN_BEGIN
RUN(nothing_is_wrong_with_the_sample);
RUN(headers);
RUN(cut_off);
RUN(instructions_that_are_none);
RUN(ids);
RUN(order);
RUN(blocks);
RUN(any_word_may_be_wrong);
TEST_MAIN_END
