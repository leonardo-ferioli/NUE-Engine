// The translation of pixel programs, without a graphics card. Sources of truth: the header of Khronos for the numbers (spirv.hpp and GLSL.std.450.h, as SPIRV-Cross carries them), the SPIR-V specification for
// the rules of the structural check, and SPIRV-Cross for whether anybody else can read what is written.
#include "device/own_programs.hpp"
#include "programs.hpp"
#include "shader/cross.hpp"
#include "spirv/check.hpp"
#include "spirv/pixel.hpp"
#include "spirv/vertex.hpp"

#include "nue_test.h"

#include "GLSL.std.450.h"
#include "spirv.hpp"
#include "spirv_cross.hpp"

#include <algorithm>
#include <functional>

using namespace raster_test;
namespace sv = nue::legacy::raster::spirv;
namespace shader = nue::legacy::raster::shader;

namespace {

std::vector<PixelProgram> everything() {
    std::vector<PixelProgram> all;
    for (const SceneProgram& s : scene_programs()) all.push_back(s.program);
    for (const OperationProgram& o : operation_programs()) all.push_back(o.program);
    for (const OperationProgram& o : texture_programs()) all.push_back(o.program);
    for (unsigned n = 0; n < unsigned(gpu::Own::count); ++n) all.push_back(gpu::own_program(gpu::Own(n)));
    // The largest that a program may be: every temp, every constant, every texture both ways, and the target.
    ProgramBuilder b;
    auto sum = b.target();
    unsigned used = 0;
    for (unsigned n = 0; n < PixelProgram::kMaxSamplers; ++n, used += 4) sum = b.add(b.add(sum, b.sample(n, b.texcoord())), b.fetch(n, b.extra()));
    for (unsigned n = 0; used < PixelProgram::kMaxTemps; ++n, ++used) sum = b.mad(sum, b.constant(n % PixelProgram::kMaxConstants), b.position());
    b.output(sum);
    b.output_depth(b.constant(PixelProgram::kMaxConstants - 1));
    all.push_back(b.finish("the largest"));
    // The smallest.
    ProgramBuilder nothing;
    nothing.output(nothing.color1());
    all.push_back(nothing.finish("the smallest"));
    return all;
}

}  // namespace

TEST_CASE(numbers) {
#define SAME(ours, theirs) CHECK_EQ(unsigned(sv::Code::ours), unsigned(spv::theirs))
    SAME(name, OpName); SAME(member_name, OpMemberName); SAME(ext_inst_import, OpExtInstImport); SAME(ext_inst, OpExtInst); SAME(memory_model, OpMemoryModel); SAME(entry_point, OpEntryPoint);
    SAME(execution_mode, OpExecutionMode); SAME(capability, OpCapability); SAME(type_void, OpTypeVoid); SAME(type_bool, OpTypeBool); SAME(type_int, OpTypeInt); SAME(type_float, OpTypeFloat);
    SAME(type_vector, OpTypeVector); SAME(type_image, OpTypeImage); SAME(type_sampler, OpTypeSampler); SAME(type_sampled_image, OpTypeSampledImage); SAME(type_array, OpTypeArray); SAME(type_struct, OpTypeStruct);
    SAME(type_pointer, OpTypePointer); SAME(type_function, OpTypeFunction); SAME(constant, OpConstant); SAME(constant_composite, OpConstantComposite); SAME(function, OpFunction); SAME(function_end, OpFunctionEnd);
    SAME(variable, OpVariable); SAME(load, OpLoad); SAME(store, OpStore); SAME(access_chain, OpAccessChain); SAME(decorate, OpDecorate); SAME(member_decorate, OpMemberDecorate);
    SAME(vector_shuffle, OpVectorShuffle); SAME(composite_construct, OpCompositeConstruct); SAME(composite_extract, OpCompositeExtract); SAME(sampled_image, OpSampledImage);
    SAME(image_sample_implicit_lod, OpImageSampleImplicitLod); SAME(image_sample_explicit_lod, OpImageSampleExplicitLod); SAME(image_fetch, OpImageFetch); SAME(convert_f_to_u, OpConvertFToU);
    SAME(convert_f_to_s, OpConvertFToS); SAME(convert_u_to_f, OpConvertUToF); SAME(f_negate, OpFNegate); SAME(f_add, OpFAdd); SAME(f_sub, OpFSub); SAME(f_mul, OpFMul); SAME(f_div, OpFDiv); SAME(dot, OpDot);
    SAME(all, OpAll); SAME(logical_or, OpLogicalOr); SAME(logical_and, OpLogicalAnd); SAME(select, OpSelect); SAME(u_less_than, OpULessThan); SAME(s_less_than, OpSLessThan);
    SAME(s_greater_than_equal, OpSGreaterThanEqual); SAME(f_ord_equal, OpFOrdEqual); SAME(f_unord_not_equal, OpFUnordNotEqual); SAME(f_ord_less_than, OpFOrdLessThan); SAME(f_ord_less_than_equal, OpFOrdLessThanEqual);
    SAME(shift_right_logical, OpShiftRightLogical); SAME(shift_right_arithmetic, OpShiftRightArithmetic); SAME(shift_left_logical, OpShiftLeftLogical); SAME(bitwise_or, OpBitwiseOr); SAME(bitwise_xor, OpBitwiseXor);
    SAME(bitwise_and, OpBitwiseAnd); SAME(selection_merge, OpSelectionMerge); SAME(label, OpLabel); SAME(branch, OpBranch); SAME(branch_conditional, OpBranchConditional); SAME(kill, OpKill); SAME(return_void, OpReturn);
#undef SAME
#define SAME(ours, theirs) CHECK_EQ(unsigned(sv::ours), unsigned(theirs))
    SAME(Function::round_even, GLSLstd450RoundEven); SAME(Function::absolute, GLSLstd450FAbs); SAME(Function::floor, GLSLstd450Floor); SAME(Function::exp2, GLSLstd450Exp2); SAME(Function::log2, GLSLstd450Log2);
    SAME(Function::sqrt, GLSLstd450Sqrt); SAME(Function::s_min, GLSLstd450SMin); SAME(Function::s_max, GLSLstd450SMax); SAME(Function::n_min, GLSLstd450NMin); SAME(Function::n_max, GLSLstd450NMax);
    SAME(Storage::uniform_constant, spv::StorageClassUniformConstant); SAME(Storage::input, spv::StorageClassInput); SAME(Storage::uniform, spv::StorageClassUniform); SAME(Storage::output, spv::StorageClassOutput);
    SAME(Decoration::block, spv::DecorationBlock); SAME(Decoration::array_stride, spv::DecorationArrayStride); SAME(Decoration::built_in, spv::DecorationBuiltIn); SAME(Decoration::location, spv::DecorationLocation);
    SAME(Decoration::binding, spv::DecorationBinding); SAME(Decoration::descriptor_set, spv::DecorationDescriptorSet); SAME(Decoration::offset, spv::DecorationOffset);
    SAME(BuiltIn::position, spv::BuiltInPosition); SAME(BuiltIn::point_size, spv::BuiltInPointSize); SAME(BuiltIn::frag_coord, spv::BuiltInFragCoord); SAME(BuiltIn::frag_depth, spv::BuiltInFragDepth);
    SAME(Model::vertex, spv::ExecutionModelVertex); SAME(Model::pixel, spv::ExecutionModelFragment); SAME(Mode::origin_upper_left, spv::ExecutionModeOriginUpperLeft); SAME(Mode::depth_replacing, spv::ExecutionModeDepthReplacing);
    SAME(kMagic, spv::MagicNumber); SAME(kImageOperandLod, spv::ImageOperandsLodMask);
#undef SAME
}

TEST_CASE(every_program_is_a_module) {
    const std::vector<PixelProgram> all = everything();
    std::vector<bool> seen(size_t(Op::count), false);
    for (const PixelProgram& p : all) {
        CHECK(p.check().empty());
        for (const Operation& o : p.operations) seen[size_t(o.op)] = true;
        for (const bool bias : {false, true}) {
            const std::string wrong = sv::check(sv::translate(p, bias).words);
            if (!wrong.empty()) std::printf("  %s: %s\n", p.name.c_str(), wrong.c_str());
            CHECK(wrong.empty());
        }
    }
    for (size_t op = 0; op < seen.size(); ++op) {
        if (!seen[op]) std::printf("  operation %u is in no program\n", unsigned(op));
        CHECK(seen[op]);
    }
    CHECK(sv::check(sv::vertex_module()).empty());
}

TEST_CASE(others_can_read_it) {
    auto readable = [](const sv::Words& words, sv::Model stage, const std::string& name) {
        for (shader::Language language : {shader::Language::hlsl, shader::Language::glsl, shader::Language::glsl_es, shader::Language::msl}) {
            std::string text, error;
            const bool fine = shader::cross(words, stage, language, text, error);
            if (!fine) std::printf("  %s: %s\n", name.c_str(), error.c_str());
            CHECK(fine);
            CHECK(text.find("main") != std::string::npos || text.find("xlatMtlMain") != std::string::npos);
            CHECK(text.find("unimplemented") == std::string::npos);
        }
    };
    for (const PixelProgram& p : everything()) for (const bool bias : {false, true}) readable(sv::translate(p, bias).words, sv::Model::pixel, p.name);
    readable(sv::vertex_module(), sv::Model::vertex, "vertex");
}

// What another reader finds in the module is what the device is told: the places of bgfx's Vulkan renderer, and the size of the block.
TEST_CASE(places) {
    ProgramBuilder b;
    b.output(b.add(b.add(b.sample(1, b.texcoord()), b.fetch(4, b.extra())), b.add(b.constant(6), b.add(b.target(), b.fetch(7, b.texcoord())))));
    const sv::PixelModule module = sv::translate(b.finish("places"), true);
    CHECK_EQ(module.constants, 7u);
    CHECK_EQ(unsigned(module.sized), 1u << 4 | 1u << 7);
    CHECK_EQ(module.bias_at(), 9u);
    CHECK_EQ(module.vectors(), 10u);
    CHECK_EQ(unsigned(module.sampled), 1u << 1);
    CHECK_EQ(unsigned(module.stages()), 1u << 1 | 1u << 4 | 1u << 7 | 1u << 8);

    const spirv_cross::Compiler reader(module.words);
    const spirv_cross::ShaderResources found = reader.get_shader_resources();
    auto places = [&](const auto& resources) {
        std::vector<unsigned> all;
        for (const auto& r : resources) {
            CHECK_EQ(reader.get_decoration(r.id, spv::DecorationDescriptorSet), 0u);
            all.push_back(reader.get_decoration(r.id, spv::DecorationBinding));
        }
        std::sort(all.begin(), all.end());
        return all;
    };
    CHECK(places(found.separate_images) == (std::vector<unsigned>{2 + 1, 2 + 4, 2 + 7, 2 + 8}));
    CHECK(places(found.separate_samplers) == (std::vector<unsigned>{18 + 1}));
    CHECK(places(found.uniform_buffers) == (std::vector<unsigned>{1}));
    CHECK_EQ(reader.get_declared_struct_size(reader.get_type(found.uniform_buffers[0].base_type_id)), size_t(160));
    CHECK_EQ(found.stage_inputs.size(), size_t(4));

    const spirv_cross::Compiler vertex(sv::vertex_module());
    const spirv_cross::ShaderResources stage = vertex.get_shader_resources();
    CHECK_EQ(stage.stage_inputs.size(), size_t(5));
    CHECK_EQ(stage.stage_outputs.size(), size_t(4));
    CHECK_EQ(vertex.get_decoration(stage.uniform_buffers[0].id, spv::DecorationBinding), 0u);
    CHECK_EQ(vertex.get_declared_struct_size(vertex.get_type(stage.uniform_buffers[0].base_type_id)), size_t(32));
}

// The names and places under which bgfx's other renderers look for things.
TEST_CASE(names) {
    ProgramBuilder b;
    b.output(b.mul(b.add(b.sample(2, b.texcoord()), b.fetch(2, b.extra())), b.constant(0)));
    const sv::Words words = sv::translate(b.finish("names")).words;
    std::string text, error;
    auto has = [&](const char* what) {
        const bool there = text.find(what) != std::string::npos;
        if (!there) std::printf("  no \"%s\" in:\n%s\n", what, text.c_str());
        return there;
    };
    CHECK(shader::cross(words, sv::Model::pixel, shader::Language::glsl, text, error));
    CHECK(has("#version 430"));
    CHECK(has("uniform vec4 u_raster_pixel[2]"));
    CHECK(has("sampler2D s_tex2;"));
    CHECK(has("sampler2D s_fetch2;"));
    CHECK(shader::cross(words, sv::Model::pixel, shader::Language::glsl_es, text, error));
    CHECK(has("#version 310 es"));
    CHECK(shader::cross(words, sv::Model::pixel, shader::Language::hlsl, text, error));
    CHECK(has("register(b0)"));
    CHECK(has("register(t2)"));
    CHECK(has("register(s2)"));
    CHECK(shader::cross(words, sv::Model::pixel, shader::Language::msl, text, error));
    CHECK(has("xlatMtlMain("));
    CHECK(has("_mtl_u [[buffer(0)]]"));
    CHECK(has("[[texture(2)]]"));
    CHECK(has("[[sampler(2)]]"));
    CHECK(has("u_raster_pixel[2]"));
    CHECK(shader::cross(sv::vertex_module(), sv::Model::vertex, shader::Language::hlsl, text, error));
    for (const char* semantic : {": POSITION0", ": COLOR0", ": COLOR1", ": TEXCOORD0", ": TEXCOORD1", ": SV_Position"}) CHECK(has(semantic));
    CHECK(shader::cross(sv::vertex_module(), sv::Model::vertex, shader::Language::glsl, text, error));
    for (const char* name : {"a_position", "a_color0", "a_color1", "a_texcoord0", "a_texcoord1", "uniform vec4 u_raster_vertex[2]"}) CHECK(has(name));
}

// A check that finds nothing wrong is worth something only when it does find what is.
TEST_CASE(the_check_refuses) {
    ProgramBuilder b;
    b.discard(b.less(b.texcoord(), b.constant(0)));
    b.output(b.add(b.sample(0, b.texcoord()), b.color0()));
    const sv::Words good = sv::translate(b.finish("good")).words;
    CHECK(sv::check(good).empty());
    auto refused = [&](const char* what, const std::function<void(sv::Words&)>& change) {
        sv::Words bad = good;
        change(bad);
        const std::string wrong = sv::check(bad);
        if (wrong.empty()) std::printf("  not found: %s\n", what);
        CHECK(!wrong.empty());
    };
    auto first = [](sv::Words& w, sv::Code code) -> uint32_t* {              // the first instruction of a kind
        for (size_t at = 5; at < w.size(); at += w[at] >> 16) if ((w[at] & 0xFFFF) == uint32_t(code)) return &w[at];
        return nullptr;
    };
    refused("another magic number", [](sv::Words& w) { w[0] = 1; });
    refused("a bound that is too low", [](sv::Words& w) { w[3] = 5; });
    refused("a module that is cut off", [](sv::Words& w) { w.pop_back(); });
    refused("an instruction without a length", [&](sv::Words& w) { *first(w, sv::Code::f_add) &= 0xFFFF; });
    refused("an unknown instruction", [&](sv::Words& w) { uint32_t* i = first(w, sv::Code::f_add); *i = (*i & 0xFFFF0000u) | 0x7FFF; });
    refused("an operand that does not exist yet", [&](sv::Words& w) { uint32_t* i = first(w, sv::Code::f_add); i[3] = i[2]; });
    refused("an id for the second time", [&](sv::Words& w) { uint32_t* i = first(w, sv::Code::f_add); i[2] = i[3]; });
    refused("another type of the result", [&](sv::Words& w) { uint32_t *i = first(w, sv::Code::f_add), *t = first(w, sv::Code::type_float); i[1] = t[1]; });
    refused("whole numbers added as floats", [&](sv::Words& w) { uint32_t* i = first(w, sv::Code::f_add); *i = (*i & 0xFFFF0000u) | uint32_t(sv::Code::bitwise_and); });
    refused("a lane that is not there", [&](sv::Words& w) { first(w, sv::Code::composite_extract)[4] = 7; });
    refused("an element outside of the block", [&](sv::Words& w) { uint32_t *i = first(w, sv::Code::access_chain), *length = first(w, sv::Code::type_array); i[5] = length[3]; });
    refused("a branch to something that is no label", [&](sv::Words& w) { uint32_t* i = first(w, sv::Code::branch_conditional); i[2] = i[1]; });
    refused("an input that is not listed", [&](sv::Words& w) { uint32_t* i = first(w, sv::Code::entry_point); i[(*i >> 16) - 1] = i[(*i >> 16) - 2]; });
    refused("a texture without a place", [&](sv::Words& w) {
        for (size_t at = 5; at < w.size(); at += w[at] >> 16) if ((w[at] & 0xFFFF) == uint32_t(sv::Code::decorate) && w[at + 2] == uint32_t(sv::Decoration::binding)) { w[at + 2] = uint32_t(sv::Decoration::descriptor_set); w[at + 3] = 0; return; }
    });
    refused("two at one place", [&](sv::Words& w) {
        for (size_t at = 5; at < w.size(); at += w[at] >> 16) if ((w[at] & 0xFFFF) == uint32_t(sv::Code::decorate) && w[at + 2] == uint32_t(sv::Decoration::binding)) w[at + 3] = 3;
    });
}

TEST_MAIN_BEGIN
RUN(numbers);
RUN(every_program_is_a_module);
RUN(others_can_read_it);
RUN(places);
RUN(names);
RUN(the_check_refuses);
TEST_MAIN_END
