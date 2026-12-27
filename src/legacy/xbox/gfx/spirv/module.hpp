// A small SPIR-V module writer: types and constants without duplicates, one function. Numbers from the SPIR-V specification.
// The writer of src/legacy/d3d11x/spirv/module.hpp, which is private to that layer, under a name of this module.
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nue::legacy::xbox::gfx::spv {

using Id = uint32_t;

enum Opcode : uint32_t {
    OpName = 5, OpExtension = 10, OpExtInstImport = 11, OpExtInst = 12, OpMemoryModel = 14, OpEntryPoint = 15, OpExecutionMode = 16, OpCapability = 17, OpTypeVoid = 19,
    OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeImage = 25, OpTypeSampler = 26, OpTypeSampledImage = 27, OpTypeArray = 28,
    OpTypeRuntimeArray = 29, OpTypeStruct = 30, OpTypePointer = 32, OpTypeFunction = 33, OpConstantTrue = 41, OpConstantFalse = 42, OpConstant = 43,
    OpConstantComposite = 44, OpConstantNull = 46, OpFunction = 54, OpFunctionEnd = 56, OpVariable = 59, OpImageTexelPointer = 60, OpLoad = 61, OpStore = 62,
    OpAccessChain = 65, OpArrayLength = 68, OpDecorate = 71, OpMemberDecorate = 72, OpVectorExtractDynamic = 77, OpVectorShuffle = 79,
    OpCompositeConstruct = 80, OpCompositeExtract = 81, OpCompositeInsert = 82, OpSampledImage = 86,
    OpImageSampleImplicitLod = 87, OpImageSampleExplicitLod = 88, OpImageSampleDrefImplicitLod = 89, OpImageSampleDrefExplicitLod = 90, OpImageFetch = 95, OpImageGather = 96,
    OpImageDrefGather = 97, OpImageRead = 98, OpImageWrite = 99, OpImageQuerySizeLod = 103, OpImageQuerySize = 104, OpImageQueryLod = 105, OpImageQueryLevels = 106,
    OpImageQuerySamples = 107, OpConvertFToU = 109, OpConvertFToS = 110, OpConvertSToF = 111, OpConvertUToF = 112, OpBitcast = 124, OpSNegate = 126, OpFNegate = 127,
    OpIAdd = 128, OpFAdd = 129, OpISub = 130, OpFSub = 131, OpIMul = 132, OpFMul = 133, OpUDiv = 134, OpSDiv = 135, OpFDiv = 136, OpUMod = 137, OpFRem = 140, OpFMod = 141,
    OpVectorTimesScalar = 142, OpDot = 148, OpIAddCarry = 149, OpISubBorrow = 150, OpUMulExtended = 151, OpSMulExtended = 152, OpAny = 154, OpAll = 155,
    OpIsNan = 156, OpIsInf = 157, OpLogicalOr = 166, OpLogicalAnd = 167, OpLogicalNot = 168, OpSelect = 169, OpIEqual = 170, OpINotEqual = 171,
    OpUGreaterThan = 172, OpSGreaterThan = 173, OpUGreaterThanEqual = 174, OpSGreaterThanEqual = 175, OpULessThan = 176, OpSLessThan = 177, OpULessThanEqual = 178, OpSLessThanEqual = 179,
    OpFOrdEqual = 180, OpFUnordEqual = 181, OpFOrdNotEqual = 182, OpFUnordNotEqual = 183, OpFOrdLessThan = 184, OpFUnordLessThan = 185, OpFOrdGreaterThan = 186,
    OpFUnordGreaterThan = 187, OpFOrdLessThanEqual = 188, OpFUnordLessThanEqual = 189, OpFOrdGreaterThanEqual = 190, OpFUnordGreaterThanEqual = 191,
    OpShiftRightLogical = 194, OpShiftRightArithmetic = 195, OpShiftLeftLogical = 196, OpBitwiseOr = 197, OpBitwiseXor = 198,
    OpBitwiseAnd = 199, OpNot = 200, OpBitFieldInsert = 201, OpBitFieldSExtract = 202, OpBitFieldUExtract = 203, OpBitReverse = 204, OpBitCount = 205, OpDPdx = 207, OpDPdy = 208,
    OpDPdxFine = 210, OpDPdyFine = 211, OpDPdxCoarse = 213, OpDPdyCoarse = 214, OpEmitVertex = 218, OpEndPrimitive = 219, OpControlBarrier = 224, OpMemoryBarrier = 225,
    OpAtomicExchange = 229, OpAtomicCompareExchange = 230, OpAtomicIAdd = 234, OpAtomicISub = 235, OpAtomicSMin = 236, OpAtomicUMin = 237, OpAtomicSMax = 238, OpAtomicUMax = 239,
    OpAtomicAnd = 240, OpAtomicOr = 241, OpAtomicXor = 242, OpPhi = 245, OpLoopMerge = 246, OpSelectionMerge = 247, OpLabel = 248, OpBranch = 249, OpBranchConditional = 250, OpSwitch = 251,
    OpKill = 252, OpReturn = 253, OpUnreachable = 255, OpDemoteToHelperInvocation = 5380,
};
enum Storage : uint32_t { UniformConstant = 0, Input = 1, Uniform = 2, Output = 3, Workgroup = 4, Private = 6, Function = 7, Image = 11 };
enum Decoration : uint32_t {
    DecBlock = 2, DecBufferBlock = 3, DecArrayStride = 6, DecBuiltIn = 11, DecNoPerspective = 13, DecFlat = 14, DecCentroid = 16, DecSample = 17, DecInvariant = 18,
    DecNonWritable = 24, DecNonReadable = 25, DecLocation = 30, DecBinding = 33, DecDescriptorSet = 34, DecOffset = 35, DecNoContraction = 42,
};
enum BuiltIn : uint32_t {
    BiPosition = 0, BiPointSize = 1, BiClipDistance = 3, BiCullDistance = 4, BiPrimitiveId = 7, BiInvocationId = 8, BiLayer = 9, BiViewportIndex = 10, BiFragCoord = 15, BiFrontFacing = 17,
    BiSampleId = 18, BiSampleMask = 20, BiFragDepth = 22, BiWorkgroupId = 26, BiLocalInvocationId = 27, BiGlobalInvocationId = 28, BiLocalInvocationIndex = 29,
    BiVertexIndex = 42, BiInstanceIndex = 43, BiBaseVertex = 4424, BiBaseInstance = 4425,
};
enum Capability : uint32_t {
    CapShader = 1, CapGeometry = 2, CapGeometryPointSize = 24, CapImageGatherExtended = 25, CapStorageImageMultisample = 27, CapClipDistance = 32, CapCullDistance = 33, CapImageCubeArray = 34,
    CapSampleRateShading = 35, CapSampled1D = 43, CapImage1D = 44, CapSampledCubeArray = 45, CapSampledBuffer = 46, CapImageBuffer = 47, CapImageMSArray = 48,
    CapImageQuery = 50, CapDerivativeControl = 51, CapStorageImageReadWithoutFormat = 55, CapStorageImageWriteWithoutFormat = 56, CapMultiViewport = 57, CapDrawParameters = 4427,
    CapDemoteToHelperInvocation = 5379,
};
enum Glsl : uint32_t {
    GRoundEven = 2, GTrunc = 3, GFAbs = 4, GFSign = 6, GFloor = 8, GCeil = 9, GFract = 10, GSin = 13, GCos = 14, GPow = 26, GExp = 27, GLog = 28, GExp2 = 29,
    GLog2 = 30, GSqrt = 31, GInverseSqrt = 32, GFMin = 37, GUMin = 38, GSMin = 39, GFMax = 40, GUMax = 41, GSMax = 42, GFClamp = 43, GUClamp = 44, GSClamp = 45, GFMix = 46, GFma = 50, GLength = 66, GNormalize = 69,
    GReflect = 71, GPackHalf2x16 = 58, GUnpackHalf2x16 = 62, GFindILsb = 73, GFindSMsb = 74, GFindUMsb = 75, GNMin = 79, GNMax = 80, GNClamp = 81,
};
enum ImageOperandBits : uint32_t { IoBias = 1, IoLod = 2, IoGrad = 4, IoConstOffset = 8, IoOffset = 16, IoSample = 64 };

class Module {
public:
    using Words = std::vector<uint32_t>;

    Id new_id() { return next_++; }
    static void put(Words& to, uint32_t op, const Words& operands) { to.push_back(uint32_t(operands.size() + 1) << 16 | op); to.insert(to.end(), operands.begin(), operands.end()); }
    static Words text(const std::string& s) { Words w(s.size() / 4 + 1); std::memcpy(w.data(), s.data(), s.size()); return w; }

    // ---- types and constants: the same request returns the same id
    Id type(uint32_t op, const Words& operands) {
        Words key{op}; key.insert(key.end(), operands.begin(), operands.end());
        auto [it, fresh] = cache_.try_emplace(std::move(key), 0);
        if (fresh) { it->second = new_id(); Words w{it->second}; w.insert(w.end(), operands.begin(), operands.end()); put(globals_, op, w); }
        return it->second;
    }
    Id constant(uint32_t op, Id type_id, const Words& operands) {
        Words key{op | 0x10000u, type_id}; key.insert(key.end(), operands.begin(), operands.end());
        auto [it, fresh] = cache_.try_emplace(std::move(key), 0);
        if (fresh) { it->second = new_id(); Words w{type_id, it->second}; w.insert(w.end(), operands.begin(), operands.end()); put(globals_, op, w); }
        return it->second;
    }
    // A type that must not be shared, because it is decorated for one use.
    Id own_type(uint32_t op, const Words& operands) { const Id id = new_id(); Words w{id}; w.insert(w.end(), operands.begin(), operands.end()); put(globals_, op, w); return id; }

    Id t_void() { return type(OpTypeVoid, {}); }
    Id t_bool() { return type(OpTypeBool, {}); }
    Id t_float() { return type(OpTypeFloat, {32}); }
    Id t_uint() { return type(OpTypeInt, {32, 0}); }
    Id t_int() { return type(OpTypeInt, {32, 1}); }
    Id t_vec(Id c, uint32_t n) { return n == 1 ? c : type(OpTypeVector, {c, n}); }
    Id t_ptr(uint32_t storage, Id t) { return type(OpTypePointer, {storage, t}); }
    Id t_array(Id t, uint32_t n) { return type(OpTypeArray, {t, u32(n)}); }
    Id u32(uint32_t v) { return constant(OpConstant, t_uint(), {v}); }
    Id i32(int32_t v) { return constant(OpConstant, t_int(), {uint32_t(v)}); }
    Id f32(float v) { uint32_t b; std::memcpy(&b, &v, 4); return constant(OpConstant, t_float(), {b}); }
    Id null_of(Id t) { return constant(OpConstantNull, t, {}); }

    // ---- module level
    void capability(uint32_t c) { capabilities_[c] = true; }
    void extension(const std::string& e) { extensions_[e] = true; }
    void execution_mode(const Words& mode) { modes_.push_back(mode); }
    void decorate(Id id, const Words& d) { Words w{id}; w.insert(w.end(), d.begin(), d.end()); put(decorations_, OpDecorate, w); }
    void decorate_member(Id id, uint32_t member, const Words& d) { Words w{id, member}; w.insert(w.end(), d.begin(), d.end()); put(decorations_, OpMemberDecorate, w); }
    void name(Id id, const std::string& s) { Words w{id}; const Words t = text(s); w.insert(w.end(), t.begin(), t.end()); put(names_, OpName, w); }
    Id global(uint32_t storage, Id t, Id initializer = 0) {
        const Id id = new_id(); Words w{t_ptr(storage, t), id, storage}; if (initializer) w.push_back(initializer);
        put(globals_, OpVariable, w);
        if (storage == Input || storage == Output) interface_.push_back(id);
        return id;
    }
    Id local(Id t, Id initializer = 0) {
        const Id id = new_id(); Words w{t_ptr(Function, t), id, Function}; if (initializer) w.push_back(initializer);
        put(locals_, OpVariable, w); return id;
    }

    // ---- code
    Words code;
    void op(uint32_t o, const Words& operands) { if (o == OpLabel) block_.clear(); put(code, o, operands); }
    Id op_id(uint32_t o, Id t, const Words& operands) { const Id id = new_id(); Words w{t, id}; w.insert(w.end(), operands.begin(), operands.end()); put(code, o, w); return id; }
    // The same for an operation without side effects: inside a block, the same request returns the same id.
    Id pure(uint32_t o, Id t, const Words& operands) {
        Words key{o, t}; key.insert(key.end(), operands.begin(), operands.end());
        auto [it, fresh] = block_.try_emplace(std::move(key), 0);
        if (fresh) it->second = op_id(o, t, operands);
        return it->second;
    }
    Id bitcast(Id t, Id from_type, Id v) {
        if (const auto it = cast_from_.find(v); it != cast_from_.end() && it->second.first == t) return it->second.second;   // there and back
        const Id r = pure(OpBitcast, t, {v});
        cast_from_[r] = {from_type, v};
        return r;
    }
    // `parts`: component numbers over the pair (a, b), each `size_a` wide. Remembered, so that reading one component goes straight to where it was made.
    Id shuffle(Id t, Id a, Id b, uint32_t size_a, const Words& parts) {
        Words w{a, b}; w.insert(w.end(), parts.begin(), parts.end());
        const Id r = pure(OpVectorShuffle, t, w);
        auto& from = made_of_[r];
        if (from.empty()) for (const uint32_t p : parts) from.push_back(origin(p < size_a ? a : b, p < size_a ? p : p - size_a));
        return r;
    }
    Id construct(Id t, const Words& scalars) {
        const Id r = pure(OpCompositeConstruct, t, scalars);
        auto& from = made_of_[r];
        if (from.empty()) for (const Id s : scalars) from.push_back({s, kWhole});
        return r;
    }
    Id insert(Id t, Id vec4, Id scalar, uint32_t component) {
        std::vector<std::pair<Id, uint32_t>> from;
        for (uint32_t i = 0; i < 4; ++i) from.push_back(i == component ? std::pair{scalar, kWhole} : origin(vec4, i));
        const Id r = pure(OpCompositeInsert, t, {scalar, vec4, component});
        made_of_[r] = std::move(from);
        return r;
    }
    Id extract(Id scalar_type, Id v, uint32_t component) {
        const auto [from, c] = origin(v, component);
        return c == kWhole ? from : pure(OpCompositeExtract, scalar_type, {from, c});
    }
    Id ext(uint32_t fn, Id t, const Words& operands) { Words w{glsl_, fn}; w.insert(w.end(), operands.begin(), operands.end()); return op_id(OpExtInst, t, w); }

    Words finish(uint32_t execution_model) {
        const Id fn_type = type(OpTypeFunction, {t_void()}), void_type = t_void(), main = new_id(), entry = new_id();
        Words m{0x07230203, 0x00010000, 0, 0, 0};
        for (const auto& [c, _] : capabilities_) put(m, OpCapability, {c});
        for (const auto& [e, _] : extensions_) put(m, OpExtension, text(e));
        { Words w{glsl_}; const Words t = text("GLSL.std.450"); w.insert(w.end(), t.begin(), t.end()); put(m, OpExtInstImport, w); }
        put(m, OpMemoryModel, {0, 1});
        { Words w{execution_model, main}; const Words t = text("main"); w.insert(w.end(), t.begin(), t.end()); w.insert(w.end(), interface_.begin(), interface_.end()); put(m, OpEntryPoint, w); }
        for (const Words& mode : modes_) { Words w{main}; w.insert(w.end(), mode.begin(), mode.end()); put(m, OpExecutionMode, w); }
        for (const Words* part : {&names_, &decorations_, &globals_}) m.insert(m.end(), part->begin(), part->end());
        put(m, OpFunction, {void_type, main, 0, fn_type});
        put(m, OpLabel, {entry});
        m.insert(m.end(), locals_.begin(), locals_.end()); m.insert(m.end(), code.begin(), code.end());
        put(m, OpFunctionEnd, {});
        m[3] = next_;
        return m;
    }

private:
    static constexpr uint32_t kWhole = 0xffffffff;   // the origin is a scalar
    std::pair<Id, uint32_t> origin(Id v, uint32_t c) const { const auto it = made_of_.find(v); return it == made_of_.end() ? std::pair{v, c} : it->second[c]; }
    std::map<Words, Id> block_;
    std::unordered_map<Id, std::vector<std::pair<Id, uint32_t>>> made_of_;
    std::unordered_map<Id, std::pair<Id, Id>> cast_from_;
    Id next_ = 1;
    const Id glsl_ = new_id();
    std::map<Words, Id> cache_;
    std::map<uint32_t, bool> capabilities_;
    std::map<std::string, bool> extensions_;
    std::vector<Words> modes_;
    Words names_, decorations_, globals_, locals_, interface_;
};

}  // namespace nue::legacy::xbox::gfx::spv
