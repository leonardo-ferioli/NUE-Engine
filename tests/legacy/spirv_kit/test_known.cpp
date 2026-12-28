// Every instruction that a shader can have is either carried out or refused by its name; none passes in silence.
#include "kit.hpp"

#include <algorithm>
#include <iterator>

using namespace kit;

static const char kSays[] = "is not known to the evaluator";

// Instructions inside functions. What comes with subgroups (333 to 366) and sparse images (305 to 316, 320) is not in the list.
static constexpr uint32_t kUnknown[] = {
    64, 67, 113, 114, 115, 117, 120,                  // OpCopyMemorySized, OpPtrAccessChain, conversions to other widths and of pointers
    OpEmitVertex, OpEndPrimitive, 220, 221,           // and with a stream
    400,                                              // OpCopyLogical
};
static bool is_unknown(uint32_t op) {
    return (op >= 305 && op <= 320 && op != OpNoLine) || (op >= 333 && op <= 366) || std::find(std::begin(kUnknown), std::end(kUnknown), op) != std::end(kUnknown);
}

// One instruction with an operand of each kind that it must have, whatever it is worth.
static Words with_one(const isa::OpInfo& info) {
    const bool geometry = info.number == OpEmitVertex || info.number == OpEndPrimitive;
    Shader s(geometry ? kGeometry : kFragment);
    if (info.capability) s.capability(info.capability);
    Words operands;
    bool typed = false;
    for (const char* c = info.shape; *c; ++c) {
        if (c[1] == '?' || c[1] == '*') { ++c; continue; }
        switch (*c) {
            case 'T': typed = true; break;
            case 'R': if (!typed) operands.push_back(s.new_id()); break;
            case 'i': operands.push_back(s.u32(1)); break;
            case 's': operands.push_back('x'); break;
            case 'x': operands.push_back(GSin); break;
            case 'q': operands.push_back(OpIAdd); break;
            default: operands.push_back(0); break;
        }
    }
    if (typed) s.op_id(info.number, s.t_uint(), operands);
    else s.op(info.number, operands);
    return s.done();
}

TEST_CASE(instructions) {
    uint32_t known = 0, unknown = 0;
    for (uint32_t op = 0; op < 0x10000; ++op) {
        const isa::OpInfo* info = isa::find(op);
        if (!info) continue;
        Invocation io;
        const std::string says = failure(with_one(*info), io), wanted = std::string(info->name) + ": " + kSays;
        const bool refused = says.find(wanted) != std::string::npos;
        if (refused != is_unknown(op)) { std::printf("  %s: \"%s\"\n", info->name, says.c_str()); CHECK(false); }
        ++(refused ? unknown : known);
    }
    std::printf("  %u known, %u not\n", unsigned(known), unsigned(unknown));
    CHECK(known > 150 && unknown > 50);
    // A number that is none at all.
    Shader s;
    s.op(9999, {});
    CHECK(has(refusal(s.done()), "opcode 9999: no instruction of a shader"));
}

TEST_CASE(atomics_on_images) {
    Shader s;
    const Id u = s.t_uint(), type = s.type(OpTypeImage, {u, 1, 0, 0, 0, 2, 33}), image = s.buffer(UniformConstant, type, 0);        // R32ui
    const Id place = s.op_id(OpImageTexelPointer, s.t_ptr(Image, u), {image, s.make(I(0, 0)), s.u32(0)});
    s.op_id(OpAtomicIAdd, u, {place, s.u32(1), s.u32(0), s.u32(1)});
    Invocation io;
    CHECK(has(failure(s.done(), io), std::string("OpImageTexelPointer: ") + kSays));
}

TEST_CASE(functions_of_glsl) {
    const auto call = [](uint32_t function, uint32_t arguments) {
        Shader s;
        s.ext(function, s.t_float(), Words(arguments, s.f32(0.5f)));
        Invocation io;
        return failure(s.done(), io);
    };
    CHECK(has(call(47, 3), std::string("IMix ") + kSays));
    CHECK(has(call(59, 1), std::string("PackDouble2x32 ") + kSays));
    CHECK(has(call(65, 1), std::string("UnpackDouble2x32 ") + kSays));
    CHECK(has(call(76, 1), std::string("InterpolateAtCentroid ") + kSays));
    CHECK(has(call(77, 2), std::string("InterpolateAtSample ") + kSays));
    CHECK(has(call(78, 2), std::string("InterpolateAtOffset ") + kSays));
    for (uint32_t function = 1; function <= 81; ++function)
        for (uint32_t arguments = 1; arguments <= 3; ++arguments) {
            const std::string says = call(function, arguments);
            const bool unknown = function == 47 || function == 59 || function == 65 || (function >= 76 && function <= 78);
            if (!unknown && says.find(kSays) != std::string::npos) { std::printf("  %s\n", says.c_str()); CHECK(false); }
        }
}

// What stands in front of the functions.
TEST_CASE(declarations) {
    const auto put_in = [](uint32_t before, uint32_t op, auto operands) {
        Shader s;
        const Id f = s.t_float(), one = s.u32(1);
        Words m = s.done(), in;
        const Words w = operands(f, one, m[3]++);
        Module::put(in, op, w);
        uint32_t at = 5;
        while ((m[at] & 0xffff) != before) at += m[at] >> 16;
        m.insert(m.begin() + at, in.begin(), in.end());
        return refusal(m);
    };
    CHECK(has(put_in(OpFunction, 52, [](Id, Id one, Id fresh) { return Words{one, fresh, OpIAdd, one, one}; }), "OpSpecConstantOp: its result type is %"));
    CHECK(has(put_in(OpFunction, 52, [](Id f, Id one, Id fresh) { return Words{f, fresh, OpIAdd, one, one}; }), std::string("OpSpecConstantOp: ") + kSays));
    CHECK(has(put_in(OpFunction, 39, [](Id f, Id, Id) { return Words{f, Private}; }), std::string("OpTypeForwardPointer: ") + kSays));
    CHECK(has(put_in(OpTypeFloat, 73, [](Id, Id, Id fresh) { return Words{fresh}; }), std::string("OpDecorationGroup: ") + kSays));
    CHECK(has(put_in(OpTypeFloat, 74, [](Id f, Id, Id) { return Words{f, f}; }), std::string("OpGroupDecorate: ") + kSays));
    CHECK(has(put_in(OpTypeFloat, 75, [](Id f, Id, Id) { return Words{f, f, 0}; }), std::string("OpGroupMemberDecorate: ") + kSays));
    CHECK(has(put_in(OpTypeFloat, 332, [](Id f, Id one, Id) { return Words{f, DecOffset, one}; }), std::string("OpDecorateId: ") + kSays));
    CHECK(has(put_in(OpExecutionMode, 331, [](Id f, Id one, Id) { return Words{f, 38, one, one, one}; }), std::string("OpExecutionModeId: ") + kSays));
    Shader s;
    s.type(OpTypePointer, {13, s.t_float()});
    CHECK(has(refusal(s.done()), std::string("OpTypePointer: storage class 13 ") + kSays));
}

// Specialization constants keep the values that the module gives them.
TEST_CASE(specialization) {
    CHECK(yields(F(3, 1), [](Shader& s) {
        const Id f = s.t_float(), three = s.constant(OpSpecConstant, f, {bits(3)}), yes = s.constant(OpSpecConstantTrue, s.t_bool(), {}), no = s.constant(OpSpecConstantFalse, s.t_bool(), {});
        s.decorate(three, {DecSpecId, 0});
        const Id both = s.op_id(OpLogicalNotEqual, s.t_bool(), {yes, no}), pair = s.constant(OpSpecConstantComposite, s.t_vec(f, 2), {three, three});
        return s.op_id(OpCompositeConstruct, s.t_vec(f, 2), {s.op_id(OpCompositeExtract, f, {pair, 1}), s.op_id(OpSelect, f, {both, s.f32(1), s.f32(0)})});
    }));
}

TEST_MAIN_BEGIN
RUN(instructions);
RUN(atomics_on_images);
RUN(functions_of_glsl);
RUN(declarations);
RUN(specialization);
TEST_MAIN_END
