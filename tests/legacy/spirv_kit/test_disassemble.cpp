// A module as text: what a failed test prints.
#include "kit.hpp"

using namespace kit;

// The line that begins at a word, without the offset.
static std::string line_with(const std::string& text, const std::string& part) {
    const size_t at = text.find(part);
    if (at == std::string::npos) return {};
    const size_t begin = text.rfind('\n', at) + 1;                     // npos + 1 is the beginning
    return text.substr(begin, text.find('\n', at) - begin);
}

TEST_CASE(a_whole_module) {
    Module m;
    m.capability(CapShader);
    m.execution_mode({7});
    const Id f = m.t_float(), v4 = m.t_vec(f, 4), out = m.global(Output, v4);
    m.decorate(out, {DecLocation, 0});
    m.name(out, "colour");
    const Id half = m.f32(0.5f), all = m.constant(OpConstantComposite, v4, {half, half, half, half});
    m.op(OpStore, {out, m.op_id(OpFAdd, v4, {all, all})});
    m.op(OpReturn, {});
    const std::string expected =
        "; SPIR-V 1.0, ids below 13, 81 words\n"
        "       5:                        OpCapability Shader\n"
        "       7:                %glsl = OpExtInstImport \"GLSL.std.450\"\n"
        "      13:                        OpMemoryModel Logical GLSL450\n"
        "      16:                        OpEntryPoint Fragment %11 \"main\" %colour\n"
        "      22:                        OpExecutionMode %11 OriginUpperLeft\n"
        "      25:                        OpName %colour \"colour\"\n"
        "      29:                        OpDecorate %colour Location 0\n"
        "      33:               %float = OpTypeFloat 32\n"
        "      36:             %v4float = OpTypeVector %float 4\n"
        "      40:  %ptr_Output_v4float = OpTypePointer Output %v4float\n"
        "      44:              %colour = OpVariable %ptr_Output_v4float Output\n"
        "      48:           %float_0_5 = OpConstant %float 0.5\n"
        "      52:                   %7 = OpConstantComposite %v4float %float_0_5 %float_0_5 %float_0_5 %float_0_5\n"
        "      59:                %void = OpTypeVoid\n"
        "      61:             %fn_void = OpTypeFunction %void\n"
        "      64:                  %11 = OpFunction %void None %fn_void\n"
        "      69:                  %12 = OpLabel\n"
        "      71:                   %8 = OpFAdd %v4float %7 %7\n"
        "      76:                        OpStore %colour %8\n"
        "      79:                        OpReturn\n"
        "      80:                        OpFunctionEnd\n";
    const std::string text = disassemble(m.finish(kFragment));
    CHECK(text == expected);
    if (text != expected) std::printf("%s", text.c_str());
}

TEST_CASE(names_and_numbers) {
    Shader s;
    const Id f = s.t_float(), i32 = s.t_int();
    for (const float v : {1.0f, -0.25f, 0.1f, 1e10f, 3.14159274f}) s.f32(v);
    s.constant(OpConstant, f, {0x7f800000});
    s.constant(OpConstant, f, {0x7fc00000});
    s.i32(-5);
    s.u32(5);
    s.null_of(s.t_mat(s.t_vec(f, 3), 2));
    s.t_ptr(Uniform, s.t_array(s.t_vec(i32, 2), 5));
    s.type(OpTypeSampledImage, {s.type(OpTypeImage, {f, 1, 0, 1, 0, 1, 0})});
    const Id named = s.own_type(OpTypeStruct, {f, i32});
    s.name(named, "Per frame-data");
    s.decorate_member(named, 1, {DecOffset, 4});
    s.decorate_member(named, 0, {DecBuiltIn, BiPosition});
    const Id x = s.op_id(OpUndef, f, {}), y = s.op_id(OpUndef, f, {});
    s.name(x, "value");
    s.name(y, "value");                                                // two of one name: the second has its number too
    const Id r = s.ext(GInverseSqrt, f, {x});
    s.op(OpSelectionMerge, {r, 1});
    const std::string text = disassemble(s.done());
    for (const char* part : {" %float_1 = OpConstant %float 1\n", "%float_n0_25 = OpConstant %float -0.25\n", " %float_0_1 = OpConstant %float 0.1\n", "OpConstant %float 1e+10\n",
             "OpConstant %float 3.1415927\n", " %float_inf = OpConstant %float inf\n", "OpConstant %float nan(0x7fc00000)\n", " %int_n5 = OpConstant %int -5\n", " %uint_5 = OpConstant %uint 5\n",
             " %null_mat2v3float = OpConstantNull %mat2v3float\n", " %arr_v2int_5 = OpTypeArray %v2int %uint_5\n", " %ptr_Uniform_arr_v2int_5 = OpTypePointer Uniform %arr_v2int_5\n",
             " %image_2D_array_float = OpTypeImage %float 2D 0 1 0 1 Unknown\n", " %sampled_image_2D_array_float = OpTypeSampledImage %image_2D_array_float\n",
             "%Per_frame_data = OpTypeStruct %float %int\n", "OpMemberDecorate %Per_frame_data 1 Offset 4\n", "OpMemberDecorate %Per_frame_data 0 BuiltIn Position\n", " %value = OpUndef %float\n",
             "OpExtInst %float %glsl InverseSqrt %value\n", "OpSelectionMerge %"})
        CHECK(has(text, part));
    CHECK(has(text, "%value_" + std::to_string(y) + " = OpUndef %float\n"));
    CHECK(has(line_with(text, "OpSelectionMerge"), " Flatten"));
}

TEST_CASE(damaged_modules) {
    CHECK(disassemble({}) == "; no SPIR-V: 0 words, fewer than its header has\n");
    CHECK(has(disassemble(Words{1, 2, 3, 4, 5}), "; no SPIR-V: the first word is 1, not 0x07230203"));
    Words m = {0x07230203, 0x00010300, 0, 9, 0};
    CHECK(disassemble(m) == "; SPIR-V 1.3, ids below 9, 5 words\n");
    m.insert(m.end(), {3u << 16 | OpTypeVector, 7, 8, 2u << 16 | 9999, 77, 9u << 16 | OpReturn, 1});
    const std::string text = disassemble(m);
    CHECK(has(text, "       5:                   %7 = OpTypeVector %8 ; too few operands\n"));
    CHECK(has(text, "       8:                        opcode 9999 77 ; no instruction of a shader\n"));
    CHECK(has(text, "      10: ; OpReturn goes beyond the end of the module\n"));
    m.resize(10);
    m.push_back(OpReturn);
    CHECK(has(disassemble(m), "      10: ; OpReturn with no words, and nothing after it can be read\n"));
}

TEST_MAIN_BEGIN
RUN(a_whole_module);
RUN(names_and_numbers);
RUN(damaged_modules);
TEST_MAIN_END
