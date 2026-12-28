// The functions of GLSL.std.450.
#include "check/code.hpp"

namespace nue::legacy::spirv::detail {
namespace {

uint32_t arguments(uint32_t function) {
    switch (function) {
        case GAtan2: case GPow: case GModf: case GFMin: case GUMin: case GSMin: case GFMax: case GUMax: case GSMax: case GStep: case GFrexp: case GLdexp: case GDistance:
        case GCross: case GReflect: case 77: case 78: case GNMin: case GNMax: return 2;
        case GFClamp: case GUClamp: case GSClamp: case GFMix: case 47: case GSmoothStep: case GFma: case GFaceForward: case GRefract: case GNClamp: return 3;
        default: return 1;
    }
}

}  // namespace

bool CodeCheck::extended() {
    const Instruction& in = *in_;
    if (in.op != OpExtInst) return false;
    if (!p_.is(id(1), What::Import)) wrong(p_.show(id(1)) + " is no imported set");
    if (id(1) != p_.glsl) return true;                         // NonSemantic: nothing that runs
    const uint32_t function = in.args[1], given = uint32_t(in.args.size()) - 2;
    const char* name = isa::name_of('x', function);
    if (!name) wrong("GLSL.std.450 has no function " + std::to_string(function));
    if (given != arguments(function)) wrong(std::string(name) + " takes " + std::to_string(arguments(function)) + " arguments, not " + std::to_string(given));
    const Type& r = p_.type(in.type);
    const auto returns = [&](bool fits) { if (!fits) wrong(std::string(name) + " does not return a " + p_.describe(in.type)); };
    const auto all_like_result = [&] { for (uint32_t n = 3; n <= in.args.size(); ++n) exactly(n, in.type); };
    switch (function) {
        case GSAbs: case GSSign: case GUMin: case GSMin: case GUMax: case GSMax: case GUClamp: case GSClamp: case GFindILsb: case GFindSMsb: case GFindUMsb: {
            const uint32_t count = result(Kind::Int).count;
            for (uint32_t n = 3; n <= in.args.size(); ++n) numeric(n, Kind::Int, count);
            return true;
        }
        case GPackSnorm4x8: case GPackUnorm4x8: returns(r.kind == Kind::Int); numeric(3, Kind::Float, 4); return true;
        case GPackSnorm2x16: case GPackUnorm2x16: case GPackHalf2x16: returns(r.kind == Kind::Int); numeric(3, Kind::Float, 2); return true;
        case GUnpackSnorm4x8: case GUnpackUnorm4x8: returns(result(Kind::Float).count == 4); numeric(3, Kind::Int, 1); return true;
        case GUnpackSnorm2x16: case GUnpackUnorm2x16: case GUnpackHalf2x16: returns(result(Kind::Float).count == 2); numeric(3, Kind::Int, 1); return true;
        case GLength: case GDistance:
            returns(r.kind == Kind::Float);
            numeric(3, Kind::Float, numbers_of(3).count);
            if (function == GDistance) exactly(4, type_id(3));
            return true;
        case GCross: returns(result(Kind::Float).count == 3); all_like_result(); return true;
        case GRefract: result(Kind::Float); exactly(3, in.type); exactly(4, in.type); numeric(5, Kind::Float, 1); return true;
        case GLdexp: { const uint32_t count = result(Kind::Float).count; exactly(3, in.type); numeric(4, Kind::Int, count); return true; }
        case GModfStruct: case GFrexpStruct: {
            returns(r.kind == Kind::Struct && r.members.size() == 2);
            exactly(3, r.members[0]);
            const Numbers x = numbers_of(3), second = numbers(p_, r.members[1]);
            if (x.kind != Kind::Float) wrong_operand(3, "floats");
            returns(second.count == x.count && (function == GModfStruct ? r.members[1] == r.members[0] : second.kind == Kind::Int));
            return true;
        }
        case GModf: case GFrexp: {
            const uint32_t count = result(Kind::Float).count;
            exactly(3, in.type);
            const Id held = pointee(4).id;
            if (function == GModf ? held != in.type : numbers(p_, held).kind != Kind::Int || numbers(p_, held).count != count) wrong_operand(4, "a pointer to where the second part goes");
            writable(4);
            return true;
        }
        case GDeterminant: case GMatrixInverse: {
            const Type& m = type(3);
            if (m.kind != Kind::Matrix || p_.type(m.element).count != m.count) wrong_operand(3, "a matrix with as many rows as columns");
            returns(in.type == (function == GDeterminant ? p_.type(m.element).element : m.id));
            return true;
        }
        case 47: case 59: case 65: case 76: case 77: case 78:
            for (uint32_t n = 3; n <= in.args.size(); ++n) type_id(n);
            return true;                                       // the machine does not know them
        default:                                               // everything else: floats in, the same floats out
            result(Kind::Float);
            all_like_result();
            return true;
    }
}

}  // namespace nue::legacy::spirv::detail
