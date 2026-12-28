// A small writer of SPIR-V 1.0 modules for the layers that make shaders while the game runs: types and constants without duplicates, one entry point, one function.
// It is the writer of legacy_d3d11x (src/legacy/d3d11x/spirv/module.hpp), which is private to that layer; docs/REQUESTS_ppc.md asks to make it one.
//
//   Module m;
//   m.capability(CapShader);
//   const Id out = m.global(Output, m.t_vec(m.t_float(), 4)); m.decorate(out, {DecLocation, 0});
//   m.op(OpStore, {out, m.constant(OpConstantComposite, m.t_vec(m.t_float(), 4), {m.f32(1), m.f32(0), m.f32(0), m.f32(1)})});
//   m.op(OpReturn, {});
//   m.execution_mode({7});                    // OriginUpperLeft: every fragment shader needs it
//   std::vector<uint32_t> words = m.finish(kFragment);
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nue::legacy::spirv {

enum ExecutionModel : uint32_t { kVertex = 0, kGeometry = 3, kFragment = 4, kCompute = 5 };

using Id = uint32_t;

enum Opcode : uint32_t {
    OpNop = 0, OpUndef = 1, OpSource = 3, OpName = 5, OpMemberName = 6, OpString = 7, OpLine = 8, OpExtension = 10, OpExtInstImport = 11, OpExtInst = 12, OpMemoryModel = 14,
    OpEntryPoint = 15, OpExecutionMode = 16, OpCapability = 17,
    OpTypeVoid = 19, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeMatrix = 24, OpTypeImage = 25, OpTypeSampler = 26, OpTypeSampledImage = 27,
    OpTypeArray = 28, OpTypeRuntimeArray = 29, OpTypeStruct = 30, OpTypePointer = 32, OpTypeFunction = 33,
    OpConstantTrue = 41, OpConstantFalse = 42, OpConstant = 43, OpConstantComposite = 44, OpConstantNull = 46, OpSpecConstantTrue = 48, OpSpecConstantFalse = 49,
    OpSpecConstant = 50, OpSpecConstantComposite = 51,
    OpFunction = 54, OpFunctionParameter = 55, OpFunctionEnd = 56, OpFunctionCall = 57,
    OpVariable = 59, OpImageTexelPointer = 60, OpLoad = 61, OpStore = 62, OpCopyMemory = 63, OpAccessChain = 65, OpInBoundsAccessChain = 66, OpArrayLength = 68,
    OpDecorate = 71, OpMemberDecorate = 72,
    OpVectorExtractDynamic = 77, OpVectorInsertDynamic = 78, OpVectorShuffle = 79, OpCompositeConstruct = 80, OpCompositeExtract = 81, OpCompositeInsert = 82, OpCopyObject = 83,
    OpTranspose = 84,
    OpSampledImage = 86, OpImageSampleImplicitLod = 87, OpImageSampleExplicitLod = 88, OpImageSampleDrefImplicitLod = 89, OpImageSampleDrefExplicitLod = 90,
    OpImageSampleProjImplicitLod = 91, OpImageSampleProjExplicitLod = 92, OpImageSampleProjDrefImplicitLod = 93, OpImageSampleProjDrefExplicitLod = 94, OpImageFetch = 95,
    OpImageGather = 96, OpImageDrefGather = 97, OpImageRead = 98, OpImageWrite = 99, OpImage = 100, OpImageQuerySizeLod = 103, OpImageQuerySize = 104, OpImageQueryLod = 105,
    OpImageQueryLevels = 106, OpImageQuerySamples = 107,
    OpConvertFToU = 109, OpConvertFToS = 110, OpConvertSToF = 111, OpConvertUToF = 112, OpQuantizeToF16 = 116, OpBitcast = 124,
    OpSNegate = 126, OpFNegate = 127, OpIAdd = 128, OpFAdd = 129, OpISub = 130, OpFSub = 131, OpIMul = 132, OpFMul = 133, OpUDiv = 134, OpSDiv = 135, OpFDiv = 136, OpUMod = 137,
    OpSRem = 138, OpSMod = 139, OpFRem = 140, OpFMod = 141, OpVectorTimesScalar = 142, OpMatrixTimesScalar = 143, OpVectorTimesMatrix = 144, OpMatrixTimesVector = 145,
    OpMatrixTimesMatrix = 146, OpOuterProduct = 147, OpDot = 148, OpIAddCarry = 149, OpISubBorrow = 150, OpUMulExtended = 151, OpSMulExtended = 152,
    OpAny = 154, OpAll = 155, OpIsNan = 156, OpIsInf = 157, OpLogicalEqual = 164, OpLogicalNotEqual = 165, OpLogicalOr = 166, OpLogicalAnd = 167, OpLogicalNot = 168, OpSelect = 169,
    OpIEqual = 170, OpINotEqual = 171, OpUGreaterThan = 172, OpSGreaterThan = 173, OpUGreaterThanEqual = 174, OpSGreaterThanEqual = 175, OpULessThan = 176, OpSLessThan = 177,
    OpULessThanEqual = 178, OpSLessThanEqual = 179, OpFOrdEqual = 180, OpFUnordEqual = 181, OpFOrdNotEqual = 182, OpFUnordNotEqual = 183, OpFOrdLessThan = 184,
    OpFUnordLessThan = 185, OpFOrdGreaterThan = 186, OpFUnordGreaterThan = 187, OpFOrdLessThanEqual = 188, OpFUnordLessThanEqual = 189, OpFOrdGreaterThanEqual = 190,
    OpFUnordGreaterThanEqual = 191,
    OpShiftRightLogical = 194, OpShiftRightArithmetic = 195, OpShiftLeftLogical = 196, OpBitwiseOr = 197, OpBitwiseXor = 198, OpBitwiseAnd = 199, OpNot = 200,
    OpBitFieldInsert = 201, OpBitFieldSExtract = 202, OpBitFieldUExtract = 203, OpBitReverse = 204, OpBitCount = 205,
    OpDPdx = 207, OpDPdy = 208, OpFwidth = 209, OpDPdxFine = 210, OpDPdyFine = 211, OpFwidthFine = 212, OpDPdxCoarse = 213, OpDPdyCoarse = 214, OpFwidthCoarse = 215,
    OpEmitVertex = 218, OpEndPrimitive = 219, OpControlBarrier = 224, OpMemoryBarrier = 225,
    OpAtomicLoad = 227, OpAtomicStore = 228, OpAtomicExchange = 229, OpAtomicCompareExchange = 230, OpAtomicIIncrement = 232, OpAtomicIDecrement = 233, OpAtomicIAdd = 234,
    OpAtomicISub = 235, OpAtomicSMin = 236, OpAtomicUMin = 237, OpAtomicSMax = 238, OpAtomicUMax = 239, OpAtomicAnd = 240, OpAtomicOr = 241, OpAtomicXor = 242,
    OpPhi = 245, OpLoopMerge = 246, OpSelectionMerge = 247, OpLabel = 248, OpBranch = 249, OpBranchConditional = 250, OpSwitch = 251, OpKill = 252, OpReturn = 253,
    OpReturnValue = 254, OpUnreachable = 255, OpNoLine = 317, OpTerminateInvocation = 4416, OpDemoteToHelperInvocation = 5380, OpIsHelperInvocation = 5381,
};
enum Storage : uint32_t { UniformConstant = 0, Input = 1, Uniform = 2, Output = 3, Workgroup = 4, Private = 6, Function = 7, PushConstant = 9, Image = 11, StorageBuffer = 12 };
enum Decoration : uint32_t {
    DecRelaxedPrecision = 0, DecSpecId = 1, DecBlock = 2, DecBufferBlock = 3, DecRowMajor = 4, DecColMajor = 5, DecArrayStride = 6, DecMatrixStride = 7, DecBuiltIn = 11,
    DecNoPerspective = 13, DecFlat = 14, DecCentroid = 16, DecSample = 17, DecInvariant = 18, DecNonWritable = 24, DecNonReadable = 25, DecLocation = 30, DecComponent = 31,
    DecIndex = 32, DecBinding = 33, DecDescriptorSet = 34, DecOffset = 35, DecNoContraction = 42,
};
enum BuiltIn : uint32_t {
    BiPosition = 0, BiPointSize = 1, BiClipDistance = 3, BiCullDistance = 4, BiPrimitiveId = 7, BiInvocationId = 8, BiLayer = 9, BiViewportIndex = 10, BiFragCoord = 15, BiPointCoord = 16,
    BiFrontFacing = 17, BiSampleId = 18, BiSamplePosition = 19, BiSampleMask = 20, BiFragDepth = 22, BiHelperInvocation = 23, BiNumWorkgroups = 24, BiWorkgroupId = 26, BiLocalInvocationId = 27, BiGlobalInvocationId = 28, BiLocalInvocationIndex = 29,
    BiVertexIndex = 42, BiInstanceIndex = 43, BiBaseVertex = 4424, BiBaseInstance = 4425,
};
enum Capability : uint32_t {
    CapShader = 1, CapGeometry = 2, CapGeometryPointSize = 24, CapImageGatherExtended = 25, CapStorageImageMultisample = 27, CapClipDistance = 32, CapCullDistance = 33, CapImageCubeArray = 34,
    CapSampleRateShading = 35, CapSampledRect = 37, CapSampled1D = 43, CapImage1D = 44, CapSampledCubeArray = 45, CapSampledBuffer = 46, CapImageBuffer = 47, CapImageMSArray = 48,
    CapImageQuery = 50, CapDerivativeControl = 51, CapStorageImageReadWithoutFormat = 55, CapStorageImageWriteWithoutFormat = 56, CapMultiViewport = 57, CapDrawParameters = 4427,
    CapDemoteToHelperInvocation = 5379,
};
enum Glsl : uint32_t {
    GRound = 1, GRoundEven = 2, GTrunc = 3, GFAbs = 4, GSAbs = 5, GFSign = 6, GSSign = 7, GFloor = 8, GCeil = 9, GFract = 10, GRadians = 11, GDegrees = 12, GSin = 13, GCos = 14,
    GTan = 15, GAsin = 16, GAcos = 17, GAtan = 18, GSinh = 19, GCosh = 20, GTanh = 21, GAsinh = 22, GAcosh = 23, GAtanh = 24, GAtan2 = 25, GPow = 26, GExp = 27, GLog = 28,
    GExp2 = 29, GLog2 = 30, GSqrt = 31, GInverseSqrt = 32, GDeterminant = 33, GMatrixInverse = 34, GModf = 35, GModfStruct = 36, GFMin = 37, GUMin = 38, GSMin = 39, GFMax = 40,
    GUMax = 41, GSMax = 42, GFClamp = 43, GUClamp = 44, GSClamp = 45, GFMix = 46, GStep = 48, GSmoothStep = 49, GFma = 50, GFrexp = 51, GFrexpStruct = 52, GLdexp = 53,
    GPackSnorm4x8 = 54, GPackUnorm4x8 = 55, GPackSnorm2x16 = 56, GPackUnorm2x16 = 57, GPackHalf2x16 = 58, GUnpackSnorm2x16 = 60, GUnpackUnorm2x16 = 61, GUnpackHalf2x16 = 62,
    GUnpackSnorm4x8 = 63, GUnpackUnorm4x8 = 64, GLength = 66, GDistance = 67, GCross = 68, GNormalize = 69, GFaceForward = 70, GReflect = 71, GRefract = 72, GFindILsb = 73,
    GFindSMsb = 74, GFindUMsb = 75, GNMin = 79, GNMax = 80, GNClamp = 81,
};
enum ImageOperandBits : uint32_t { IoBias = 1, IoLod = 2, IoGrad = 4, IoConstOffset = 8, IoOffset = 16, IoConstOffsets = 32, IoSample = 64, IoMinLod = 128 };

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
    Id t_mat(Id column, uint32_t n) { return type(OpTypeMatrix, {column, n}); }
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
    // Whole functions besides the main one, from OpFunction to OpFunctionEnd, written with put(). An id from new_id() names one before it is written, so that code calls it.
    Words functions;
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
        m.insert(m.end(), functions.begin(), functions.end());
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

}  // namespace nue::legacy::spirv
