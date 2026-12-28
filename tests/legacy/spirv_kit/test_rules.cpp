// Modules that can be read and break a rule: what a driver would take without a word, and then draw something else or nothing.
#include "kit.hpp"

using namespace kit;

template <class Write> static bool refused(const std::string& wanted, Write write, uint32_t model = kFragment) {
    Shader s(model);
    write(s);
    const Words module = s.done();
    const std::string why = refusal(module);
    if (why.empty()) std::printf("  accepted:\n%s", disassemble(module).c_str());
    return !why.empty() && why.starts_with("word ") && has(why, wanted);
}

// The offset in a message is where the instruction lies.
TEST_CASE(the_place) {
    Shader s;
    const Id a = s.make(F(1, 2, 3, 4)), b = s.make(F(1, 2, 3)), sum = s.op_id(OpFAdd, s.t_vec(s.t_float(), 4), {a, b});
    const Words m = s.done();
    uint32_t at = 5;
    while ((m[at] & 0xffff) != OpFAdd) at += m[at] >> 16;
    CHECK_EQ(m[at + 2], sum);
    CHECK(has(refusal(m), "word " + std::to_string(at) + ": OpFAdd: operand 2 (%" + std::to_string(b) + ") is a vec3 of float, not a vec4 of float"));
    // With a name in the module, the message has it.
    Shader n;
    const Id named = n.input(0, n.t_float());
    n.name(named, "brightness");
    n.op_id(OpIAdd, n.t_int(), {n.i32(1), named});
    CHECK(has(refusal(n.done()), "OpIAdd: operand 2 (%" + std::to_string(named) + " (brightness)) is a float, not one integer"));
}

TEST_CASE(types) {
    CHECK(refused("OpFAdd: its result is a int", [](Shader& s) { s.op_id(OpFAdd, s.t_int(), {s.i32(1), s.i32(1)}); }));
    CHECK(refused("OpIAdd: operand 1", [](Shader& s) { s.op_id(OpIAdd, s.t_int(), {s.f32(1), s.i32(1)}); }));
    CHECK(refused("OpUDiv: its result is a int, not without a sign", [](Shader& s) { s.op_id(OpUDiv, s.t_int(), {s.i32(1), s.i32(1)}); }));
    CHECK(refused("OpFOrdLessThan: its result is a uint", [](Shader& s) { s.op_id(OpFOrdLessThan, s.t_uint(), {s.f32(1), s.f32(1)}); }));
    CHECK(refused("OpDot: operand 1", [](Shader& s) { s.op_id(OpDot, s.t_float(), {s.f32(1), s.f32(1)}); }));
    CHECK(refused("OpBitcast: operand 1", [](Shader& s) { s.op_id(OpBitcast, s.t_uint(), {s.make(F(1, 2))}); }));
    CHECK(refused("OpSelect: operand 1 (%", [](Shader& s) { s.op_id(OpSelect, s.t_vec(s.t_float(), 2), {s.make(B(1)), s.make(F(1, 2)), s.make(F(1, 2))}); }));
    CHECK(refused("OpCompositeExtract: index 3 into a vec3 of float", [](Shader& s) { s.op_id(OpCompositeExtract, s.t_float(), {s.make(F(1, 2, 3)), 3}); }));
    CHECK(refused("OpCompositeConstruct: 3 components for a vec4 of float", [](Shader& s) { s.op_id(OpCompositeConstruct, s.t_vec(s.t_float(), 4), {s.make(F(1, 2)), s.f32(1)}); }));
    CHECK(refused("OpVectorShuffle: component 4 of two vectors that have 4", [](Shader& s) { s.op_id(OpVectorShuffle, s.t_vec(s.t_float(), 2), {s.make(F(1, 2)), s.make(F(1, 2)), 0, 4}); }));
    CHECK(refused("OpVectorShuffle: 3 components for a vec2 of float", [](Shader& s) { s.op_id(OpVectorShuffle, s.t_vec(s.t_float(), 2), {s.make(F(1, 2)), s.make(F(1, 2)), 0, 1, 2}); }));
    CHECK(refused("OpMatrixTimesVector: operand 2", [](Shader& s) { s.op_id(OpMatrixTimesVector, s.t_vec(s.t_float(), 3), {s.null_of(s.t_mat(s.t_vec(s.t_float(), 3), 2)), s.make(F(1, 2, 3))}); }));
    CHECK(refused("OpExtInst: Pow takes 2 arguments, not 1", [](Shader& s) { s.ext(GPow, s.t_float(), {s.f32(1)}); }));
    CHECK(refused("OpExtInst: GLSL.std.450 has no function 99", [](Shader& s) { s.ext(99, s.t_float(), {s.f32(1)}); }));
    CHECK(refused("OpConstantComposite: part 1 is a int, not a float", [](Shader& s) { s.constant(OpConstantComposite, s.t_vec(s.t_float(), 2), {s.f32(1), s.i32(1)}); }));
    CHECK(refused("OpConstantComposite: 3 parts for vec2 of float", [](Shader& s) { s.constant(OpConstantComposite, s.t_vec(s.t_float(), 2), {s.f32(1), s.f32(1), s.f32(1)}); }));
}

TEST_CASE(types_that_no_shader_has) {
    CHECK(refused("OpTypeVector: 5 components", [](Shader& s) { s.type(OpTypeVector, {s.t_float(), 5}); }));
    CHECK(refused("OpTypeMatrix: columns of vec2 of int", [](Shader& s) { s.t_mat(s.t_vec(s.t_int(), 2), 2); }));
    CHECK(refused("OpTypeInt: 16 bits", [](Shader& s) { s.type(OpTypeInt, {16, 0}); }));
    CHECK(refused("OpTypeArray: a length of 0", [](Shader& s) { s.t_array(s.t_float(), 0); }));
    CHECK(refused("elements are too many for the evaluator", [](Shader& s) { s.t_array(s.t_float(), 0x7fffffff); }));
    CHECK(refused("OpTypePointer: a pointer to a pointer (Function) to float", [](Shader& s) { s.t_ptr(Function, s.t_ptr(Function, s.t_float())); }));
    CHECK(refused("OpTypeStruct: member 0 is a pointer (Function) to float", [](Shader& s) { s.type(OpTypeStruct, {s.t_ptr(Function, s.t_float())}); }));
    CHECK(refused("OpTypeFunction: a function that returns a pointer (Function) to float", [](Shader& s) { s.type(OpTypeFunction, {s.t_ptr(Function, s.t_float())}); }));
    CHECK(refused("OpVariable: a sampler outside storage class UniformConstant", [](Shader& s) { s.global(Private, s.type(OpTypeSampler, {})); }));
    CHECK(refused("OpVariable: an array without a length outside a buffer", [](Shader& s) { s.global(Private, s.type(OpTypeRuntimeArray, {s.t_float()})); }));
    CHECK(refused("OpTypePointer: storage class PushConstant is not known to the evaluator", [](Shader& s) { s.t_ptr(PushConstant, s.t_float()); }));
}

TEST_CASE(pointers) {
    CHECK(refused("OpStore: writes to %", [](Shader& s) { const Id v = s.global(Input, s.t_float()); s.decorate(v, {DecLocation, 0}); s.op(OpStore, {v, s.f32(1)}); }));
    CHECK(refused("OpStore: writes to %", [](Shader& s) {                        // a part of an input
        const Id v = s.global(Input, s.t_vec(s.t_float(), 2));
        s.decorate(v, {DecLocation, 0});
        s.op(OpStore, {s.at(Input, s.t_float(), v, {s.u32(0)}), s.f32(1)});
    }));
    CHECK(refused("OpStore: operand 2 (%", [](Shader& s) { s.op(OpStore, {s.local(s.t_float()), s.i32(1)}); }));
    CHECK(refused("OpLoad: its result is a int, and there is a float", [](Shader& s) { s.load(s.t_int(), s.local(s.t_float())); }));
    CHECK(refused("OpLoad: operand 1", [](Shader& s) { s.load(s.t_float(), s.f32(1)); }));
    CHECK(refused("OpAccessChain: index 2 into a vec2 of float", [](Shader& s) { s.at(Function, s.t_float(), s.local(s.t_vec(s.t_float(), 2)), {s.u32(2)}); }));
    CHECK(refused("chooses a member of a struct and is no constant", [](Shader& s) {
        const Id i = s.input(0, s.t_int(), true);
        s.at(Function, s.t_float(), s.local(s.type(OpTypeStruct, {s.t_float(), s.t_float()})), {i});
    }));
    CHECK(refused("OpVariable: its initial value %", [](Shader& s) { s.local(s.t_float(), s.input(0, s.t_float())); }));
    CHECK(refused("OpAtomicIAdd: operand 1", [](Shader& s) { s.op_id(OpAtomicIAdd, s.t_int(), {s.local(s.t_int()), s.u32(1), s.u32(0), s.i32(1)}); }));
}

TEST_CASE(choices) {
    CHECK(refused("OpBranchConditional: without OpSelectionMerge", [](Shader& s) {
        const Id a = s.new_id(), b = s.new_id(), after = s.new_id();
        s.choose(s.make(B(1)), a, b);
        s.begin(a); s.go(after);
        s.begin(b); s.go(after);
        s.begin(after);
    }));
    CHECK(refused("OpSwitch: without OpSelectionMerge", [](Shader& s) { const Id after = s.new_id(); s.op(OpSwitch, {s.u32(1), after}); s.begin(after); }));
    CHECK(refused("OpBranchConditional: operand 1", [](Shader& s) { const Id after = s.new_id(), a = s.new_id(); s.choose(s.u32(1), a, after, after); s.begin(a); s.go(after); s.begin(after); }));
    CHECK(refused("is the merge block of block %", [](Shader& s) {               // two choices that meet in one place
        const Id a = s.new_id(), b = s.new_id(), after = s.new_id();
        s.choose(s.make(B(1)), a, after, after);
        s.begin(a); s.choose(s.make(B(1)), b, after, after);
        s.begin(b); s.go(after);
        s.begin(after);
    }));
    CHECK(refused("out of the choice of block %", [](Shader& s) {                // from the inner choice past where it meets
        const Id a = s.new_id(), b = s.new_id(), inner = s.new_id(), after = s.new_id();
        s.choose(s.make(B(1)), a, after, after);
        s.begin(a); s.choose(s.make(B(1)), b, inner, inner);
        s.begin(b); s.go(after);
        s.begin(inner); s.go(after);
        s.begin(after);
    }));
    CHECK(refused("OpLabel: block %", [](Shader& s) {                            // a block before the one that leads to it
        const Id a = s.new_id(), b = s.new_id();
        s.go(a);
        s.begin(b); s.op(OpReturn, {});
        s.begin(a); s.go(b);
        s.block();
    }));
}

TEST_CASE(loops) {
    CHECK(refused("which has no OpLoopMerge", [](Shader& s) { const Id a = s.new_id(), after = s.new_id(); s.go(a); s.begin(a); s.choose(s.make(B(1)), a, after); s.begin(after); }));
    CHECK(refused("a second way back to block %", [](Shader& s) {
        const Id header = s.new_id(), onward = s.new_id(), more = s.new_id(), after = s.new_id();
        s.go(header);
        s.begin(header); s.loop(s.make(B(1)), onward, after, after, onward);
        s.begin(onward); s.choose(s.make(B(1)), header, more);
        s.begin(more); s.go(header);
        s.begin(after);
    }));
    CHECK(refused("without passing its continue target", [](Shader& s) {
        const Id header = s.new_id(), body = s.new_id(), onward = s.new_id(), after = s.new_id();
        s.go(header);
        s.begin(header); s.loop(s.make(B(1)), body, after, after, onward);
        s.begin(body); s.go(header);
        s.begin(onward); s.op(OpUnreachable, {});
        s.begin(after);
    }));
}

TEST_CASE(values_on_their_way) {
    CHECK(refused("is not defined on every way to here", [](Shader& s) {         // made in one of two ways, used where they meet
        const Id a = s.new_id(), after = s.new_id();
        s.choose(s.make(B(1)), a, after, after);
        s.begin(a);
        const Id v = s.op_id(OpFAdd, s.t_float(), {s.f32(1), s.f32(1)});
        s.go(after);
        s.begin(after);
        s.op_id(OpFNegate, s.t_float(), {v});
    }));
    const auto phi = [](auto parts) {
        return [parts](Shader& s) {
            const Id first = s.new_id(), a = s.new_id(), after = s.new_id();
            s.go(first);
            s.begin(first);
            s.choose(s.make(B(1)), a, after, after);
            s.begin(a);
            s.go(after);
            s.begin(after);
            s.op_id(OpPhi, s.t_float(), parts(s, first, a));
        };
    };
    CHECK(refused("OpPhi: names 1 of the 2 blocks that go to block %", phi([](Shader& s, Id, Id a) { return Words{s.f32(1), a}; })));
    CHECK(refused("is named twice", phi([](Shader& s, Id, Id a) { return Words{s.f32(1), a, s.f32(2), a}; })));
    CHECK(refused("OpPhi: operand 3", phi([](Shader& s, Id first, Id a) { return Words{s.f32(1), first, s.i32(2), a}; })));
    CHECK(refusal([&] { Shader s; phi([](Shader& t, Id first, Id a) { return Words{t.f32(1), first, t.f32(2), a}; })(s); return s.done(); }()).empty());
}

TEST_CASE(functions) {
    const auto function = [](Shader& s, Id id, Id returns, auto body) {
        Module::put(s.functions, OpFunction, {returns, id, 0, s.type(OpTypeFunction, {returns})});
        Module::put(s.functions, OpLabel, {s.new_id()});
        body();
        Module::put(s.functions, OpFunctionEnd, {});
    };
    CHECK(refused("calls itself", [&](Shader& s) {                               // by way of another
        const Id none = s.t_void(), a = s.new_id(), b = s.new_id();
        const auto calls = [&](Id other) { return [&s, none, other] { Module::put(s.functions, OpFunctionCall, {none, s.new_id(), other}); Module::put(s.functions, OpReturn, {}); }; };
        function(s, a, none, calls(b));
        function(s, b, none, calls(a));
        s.op_id(OpFunctionCall, none, {a});
    }));
    CHECK(refused("OpReturn: %", [&](Shader& s) { function(s, s.new_id(), s.t_float(), [&] { Module::put(s.functions, OpReturn, {}); }); }));
    CHECK(refused("OpReturnValue: operand 1", [&](Shader& s) { const Id one = s.i32(1); function(s, s.new_id(), s.t_float(), [&] { Module::put(s.functions, OpReturnValue, {one}); }); }));
    CHECK(refused("takes 0 arguments, not 1", [&](Shader& s) {
        const Id f = s.new_id();
        function(s, f, s.t_void(), [&] { Module::put(s.functions, OpReturn, {}); });
        s.op_id(OpFunctionCall, s.t_void(), {f, s.f32(1)});
    }));
    CHECK(refused("belongs to another function", [&](Shader& s) {
        const Id f = s.t_float(), v = s.op_id(OpFNegate, f, {s.f32(1)});
        function(s, s.new_id(), f, [&] { Module::put(s.functions, OpReturnValue, {v}); });
    }));
}

TEST_CASE(stages) {
    CHECK(refused("it has neither a Location nor a BuiltIn", [](Shader& s) { s.global(Output, s.t_float()); }));
    CHECK(refused("another variable has location 0 already", [](Shader& s) { s.output(0, s.t_vec(s.t_float(), 2)); s.output(0, s.t_float()); }));
    CHECK(refused("3 components from component 2 on are more than a location has", [](Shader& s) { s.decorate(s.output(0, s.t_vec(s.t_float(), 3)), {DecComponent, 2}); }));
    CHECK(refused("an input of integers without Flat", [](Shader& s) { s.input(0, s.t_int()); }));
    CHECK(refused("the shader writes FragDepth without the execution mode DepthReplacing", [](Shader& s) { s.decorate(s.global(Output, s.t_float()), {DecBuiltIn, BiFragDepth}); }));
    CHECK(refused("is no input of this kind of shader", [](Shader& s) { s.decorate(s.global(Input, s.t_int()), {DecBuiltIn, BiVertexIndex}); }));
    CHECK(refused("FragCoord is not", [](Shader& s) { s.decorate(s.global(Input, s.t_vec(s.t_float(), 3)), {DecBuiltIn, BiFragCoord}); }));
    CHECK(refused("only in a fragment shader", [](Shader& s) { s.op(OpKill, {}); s.block(); }, kVertex));
    CHECK(refused("only in a fragment shader", [](Shader& s) { s.op_id(OpDPdx, s.t_float(), {s.f32(1)}); }, kVertex));
    // Modes and the interface, which the writer usually takes care of.
    const auto built = [](uint32_t model) { Module m; m.capability(CapShader); m.op(OpReturn, {}); return m.finish(model); };
    CHECK(has(refusal(built(kFragment)), "OpEntryPoint: a fragment shader without the execution mode OriginUpperLeft"));
    CHECK(has(refusal(built(kCompute)), "OpEntryPoint: a compute shader without the execution mode LocalSize"));
    CHECK(has(refusal(built(1)), "OpEntryPoint: execution model TessellationControl is not known to the evaluator"));
    CHECK(refusal(built(kVertex)).empty());
    Shader s;
    const Id v = s.type(OpTypePointer, {Output, s.t_float()}), out = s.new_id();
    s.decorate(out, {DecLocation, 0});
    s.op(OpStore, {out, s.f32(1)});
    Words m = s.done();
    uint32_t at = 5;
    while ((m[at] & 0xffff) != OpFunction) at += m[at] >> 16;
    m.insert(m.begin() + at, {4u << 16 | OpVariable, v, out, uint32_t(Output)});
    CHECK(has(refusal(m), "is not in the interface of the entry point"));
}

TEST_CASE(resources) {
    const auto block = [](Shader& s, const Words& members) { const Id b = s.own_type(OpTypeStruct, members); s.decorate(b, {DecBlock}); return b; };
    const auto offsets = [](Shader& s, Id b, const Words& at) { for (uint32_t i = 0; i < at.size(); ++i) s.decorate_member(b, i, {DecOffset, at[i]}); return b; };
    CHECK(refused("it has no Binding", [&](Shader& s) { const Id b = offsets(s, block(s, {s.t_float()}), {0}); s.decorate(s.global(Uniform, b), {DecDescriptorSet, 0}); }));
    CHECK(refused("it has no DescriptorSet", [&](Shader& s) { const Id b = offsets(s, block(s, {s.t_float()}), {0}); s.decorate(s.global(Uniform, b), {DecBinding, 0}); }));
    CHECK(refused("its struct is not decorated as a Block", [&](Shader& s) { s.buffer(Uniform, offsets(s, s.own_type(OpTypeStruct, {s.t_float()}), {0}), 0); }));
    CHECK(refused("binding 1 is a buffer and an image", [&](Shader& s) { s.buffer(Uniform, offsets(s, block(s, {s.t_float()}), {0}), 1); s.buffer(UniformConstant, s.type(OpTypeSampler, {}), 1); }));
    CHECK(refused("its struct: member 1 has no Offset", [&](Shader& s) { s.buffer(Uniform, offsets(s, block(s, {s.t_float(), s.t_float()}), {0}), 0); }));
    CHECK(refused("member 1 at 4 lies in the member before it, which goes to 8", [&](Shader& s) { s.buffer(Uniform, offsets(s, block(s, {s.t_vec(s.t_float(), 2), s.t_float()}), {0, 4}), 0); }));
    CHECK(refused("member 1 at 8 crosses a boundary of 16 bytes", [&](Shader& s) { s.buffer(Uniform, offsets(s, block(s, {s.t_float(), s.t_vec(s.t_float(), 3)}), {0, 8}), 0); }));
    CHECK(refused("is a bool, which has no place in a buffer", [&](Shader& s) { s.buffer(Uniform, offsets(s, block(s, {s.t_bool()}), {0}), 0); }));
    // An array of floats: 16 bytes apart in a uniform buffer, 4 in one for storage.
    const auto array = [&](Shader& s, uint32_t stride) { const Id a = s.own_type(OpTypeArray, {s.t_float(), s.u32(4)}); if (stride) s.decorate(a, {DecArrayStride, stride}); return a; };
    CHECK(refused("is an array without an ArrayStride", [&](Shader& s) { s.buffer(Uniform, offsets(s, block(s, {array(s, 0)}), {0}), 0); }));
    CHECK(refused("ArrayStride 4 is no multiple of 16", [&](Shader& s) { s.buffer(Uniform, offsets(s, block(s, {array(s, 4)}), {0}), 0); }));
    const auto matrix = [&](Shader& s, const std::vector<Words>& decorations) {
        const Id b = offsets(s, block(s, {s.t_mat(s.t_vec(s.t_float(), 4), 4)}), {0});
        for (const Words& d : decorations) s.decorate_member(b, 0, d);
        s.buffer(Uniform, b, 0);
    };
    CHECK(refused("is a matrix, and is neither RowMajor nor ColMajor, or both", [&](Shader& s) { matrix(s, {{DecMatrixStride, 16}}); }));
    CHECK(refused("MatrixStride 0 is no multiple of 16", [&](Shader& s) { matrix(s, {{DecColMajor}}); }));
}

TEST_CASE(capabilities) {
    CHECK(refused("OpDPdxFine needs the capability DerivativeControl", [](Shader& s) { s.op_id(OpDPdxFine, s.t_float(), {s.f32(1)}); }));
    CHECK(refused("OpTypeImage: this image needs the capability SampledBuffer", [](Shader& s) { s.type(OpTypeImage, {s.t_float(), 5, 0, 0, 0, 1, 0}); }));
    CHECK(refused("OpTypeImage: this image needs the capability ImageCubeArray", [](Shader& s) { s.type(OpTypeImage, {s.t_float(), 3, 0, 1, 0, 2, 1}); }));
    CHECK(refused("StorageBuffer needs the extension SPV_KHR_storage_buffer_storage_class", [](Shader& s) { s.t_ptr(StorageBuffer, s.t_float()); }));
    CHECK(refused("needs the capability DemoteToHelperInvocation", [](Shader& s) { s.op(OpDemoteToHelperInvocation, {}); }));
    CHECK(refused("needs the extension SPV_EXT_demote_to_helper_invocation", [](Shader& s) { s.capability(CapDemoteToHelperInvocation); s.op(OpDemoteToHelperInvocation, {}); }));
    CHECK(refused("needs the capability ClipDistance", [](Shader& s) { s.decorate(s.global(Output, s.t_array(s.t_float(), 1)), {DecBuiltIn, BiClipDistance}); }, kVertex));
    CHECK(refused("of an image without a format needs the capability StorageImageWriteWithoutFormat", [](Shader& s) {
        const Id image = s.type(OpTypeImage, {s.t_float(), 1, 0, 0, 0, 2, 0});
        s.op(OpImageWrite, {s.load(image, s.buffer(UniformConstant, image, 0)), s.make(I(0, 0)), s.make(F(0, 0, 0, 0))});
    }));
}

TEST_CASE(images) {
    const auto image = [](Shader& s, uint32_t dim, uint32_t multisampled = 0) { return s.type(OpTypeImage, {s.t_float(), dim, 0, 0, multisampled, 1, 0}); };
    const auto combined = [&](Shader& s, uint32_t dim) { const Id t = s.type(OpTypeSampledImage, {image(s, dim)}); return s.load(t, s.buffer(UniformConstant, t, 0)); };
    const auto v4 = [](Shader& s) { return s.t_vec(s.t_float(), 4); };
    CHECK(refused("only a fragment shader knows how large a pixel is", [&](Shader& s) { s.op_id(OpImageSampleImplicitLod, v4(s), {combined(s, 1), s.make(F(0, 0))}); }, kVertex));
    CHECK(refused("OpImageSampleImplicitLod: operand 2", [&](Shader& s) { s.op_id(OpImageSampleImplicitLod, v4(s), {combined(s, 2), s.make(F(0, 0))}); }));
    CHECK(refused("its texel is a vec3 of float", [&](Shader& s) { s.op_id(OpImageSampleImplicitLod, s.t_vec(s.t_float(), 3), {combined(s, 1), s.make(F(0, 0))}); }));
    CHECK(refused("it needs either Lod or Grad", [&](Shader& s) { s.op_id(OpImageSampleExplicitLod, v4(s), {combined(s, 1), s.make(F(0, 0)), IoConstOffset, s.make(I(1, 1))}); }));
    CHECK(refused("Offset is for gathering only", [&](Shader& s) { s.op_id(OpImageSampleImplicitLod, v4(s), {combined(s, 1), s.make(F(0, 0)), IoOffset, s.make(I(1, 1))}); }));
    CHECK(refused("a multisampled image without Sample", [&](Shader& s) { const Id t = image(s, 1, 1); s.op_id(OpImageFetch, v4(s), {s.load(t, s.buffer(UniformConstant, t, 0)), s.make(I(0, 0))}); }));
    CHECK(refused("was made in another block", [&](Shader& s) {
        const Id t = image(s, 1), sampler = s.type(OpTypeSampler, {}), next = s.new_id();
        const Id both = s.op_id(OpSampledImage, s.type(OpTypeSampledImage, {t}), {s.load(t, s.buffer(UniformConstant, t, 0)), s.load(sampler, s.buffer(UniformConstant, sampler, 1))});
        s.go(next);
        s.begin(next);
        s.op_id(OpImageSampleImplicitLod, v4(s), {both, s.make(F(0, 0))});
    }));
}

TEST_MAIN_BEGIN
RUN(the_place);
RUN(types);
RUN(types_that_no_shader_has);
RUN(pointers);
RUN(choices);
RUN(loops);
RUN(values_on_their_way);
RUN(functions);
RUN(stages);
RUN(resources);
RUN(capabilities);
RUN(images);
TEST_MAIN_END
