// DXBC reader: the container, the signatures and the shader model 4/5 token stream of a compiled Direct3D 11 shader, as plain data.
// Written from the public documentation of the format (d3d11TokenizedProgramFormat, "Direct3D 11.3 functional specification"). It checks every length it reads:
// a damaged file gives an error, never an out-of-range read. Chunks and custom-data blocks it does not know are skipped (console compilers add their own).
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::d3d11x::dxbc {

enum class ShaderKind : uint32_t { Pixel = 0, Vertex = 1, Geometry = 2, Hull = 3, Domain = 4, Compute = 5 };

enum class Op : uint32_t {
    add = 0, and_ = 1, break_ = 2, breakc = 3, call = 4, callc = 5, case_ = 6, continue_ = 7, continuec = 8, cut = 9, default_ = 10, deriv_rtx = 11, deriv_rty = 12,
    discard = 13, div = 14, dp2 = 15, dp3 = 16, dp4 = 17, else_ = 18, emit = 19, emit_then_cut = 20, endif = 21, endloop = 22, endswitch = 23, eq = 24, exp = 25, frc = 26,
    ftoi = 27, ftou = 28, ge = 29, iadd = 30, if_ = 31, ieq = 32, ige = 33, ilt = 34, imad = 35, imax = 36, imin = 37, imul = 38, ine = 39, ineg = 40, ishl = 41, ishr = 42,
    itof = 43, label = 44, ld = 45, ld_ms = 46, log = 47, loop = 48, lt = 49, mad = 50, min = 51, max = 52, customdata = 53, mov = 54, movc = 55, mul = 56, ne = 57, nop = 58,
    not_ = 59, or_ = 60, resinfo = 61, ret = 62, retc = 63, round_ne = 64, round_ni = 65, round_pi = 66, round_z = 67, rsq = 68, sample = 69, sample_c = 70, sample_c_lz = 71,
    sample_l = 72, sample_d = 73, sample_b = 74, sqrt = 75, switch_ = 76, sincos = 77, udiv = 78, ult = 79, uge = 80, umul = 81, umad = 82, umax = 83, umin = 84, ushr = 85,
    utof = 86, xor_ = 87, dcl_resource = 88, dcl_constant_buffer = 89, dcl_sampler = 90, dcl_index_range = 91, dcl_gs_output_topology = 92, dcl_gs_input_primitive = 93,
    dcl_max_output_vertex_count = 94, dcl_input = 95, dcl_input_sgv = 96, dcl_input_siv = 97, dcl_input_ps = 98, dcl_input_ps_sgv = 99, dcl_input_ps_siv = 100,
    dcl_output = 101, dcl_output_sgv = 102, dcl_output_siv = 103, dcl_temps = 104, dcl_indexable_temp = 105, dcl_global_flags = 106, lod = 108, gather4 = 109,
    sample_pos = 110, sample_info = 111, hs_decls = 113, hs_control_point_phase = 114, hs_fork_phase = 115, hs_join_phase = 116, emit_stream = 117, cut_stream = 118,
    emit_then_cut_stream = 119, bufinfo = 121, deriv_rtx_coarse = 122, deriv_rtx_fine = 123, deriv_rty_coarse = 124, deriv_rty_fine = 125, gather4_c = 126,
    gather4_po = 127, gather4_po_c = 128, rcp = 129, f32tof16 = 130, f16tof32 = 131, uaddc = 132, usubb = 133, countbits = 134, firstbit_hi = 135, firstbit_lo = 136,
    firstbit_shi = 137, ubfe = 138, ibfe = 139, bfi = 140, bfrev = 141, swapc = 142, dcl_stream = 143, dcl_thread_group = 155, dcl_uav_typed = 156, dcl_uav_raw = 157,
    dcl_uav_structured = 158, dcl_tgsm_raw = 159, dcl_tgsm_structured = 160, dcl_resource_raw = 161, dcl_resource_structured = 162, ld_uav_typed = 163, store_uav_typed = 164,
    ld_raw = 165, store_raw = 166, ld_structured = 167, store_structured = 168, atomic_and = 169, atomic_or = 170, atomic_xor = 171, atomic_cmp_store = 172, atomic_iadd = 173,
    atomic_imax = 174, atomic_imin = 175, atomic_umax = 176, atomic_umin = 177, imm_atomic_alloc = 178, imm_atomic_consume = 179, imm_atomic_iadd = 180, imm_atomic_and = 181,
    imm_atomic_or = 182, imm_atomic_xor = 183, imm_atomic_exch = 184, imm_atomic_cmp_exch = 185, imm_atomic_imax = 186, imm_atomic_imin = 187, imm_atomic_umax = 188,
    imm_atomic_umin = 189, sync = 190,
};

enum class OperandType : uint32_t {
    Temp = 0, Input = 1, Output = 2, IndexableTemp = 3, Immediate32 = 4, Immediate64 = 5, Sampler = 6, Resource = 7, ConstantBuffer = 8, ImmediateConstantBuffer = 9, Label = 10,
    InputPrimitiveId = 11, OutputDepth = 12, Null = 13, Rasterizer = 14, OutputCoverage = 15, Stream = 16, UnorderedAccess = 30, ThreadGroupShared = 31, InputThreadId = 32,
    InputThreadGroupId = 33, InputThreadIdInGroup = 34, InputCoverage = 35, InputThreadIdInGroupFlattened = 36, InputGsInstanceId = 37, OutputDepthGreaterEqual = 38,
    OutputDepthLessEqual = 39,
};

enum class ResourceDim : uint32_t {
    Unknown = 0, Buffer = 1, Texture1D = 2, Texture2D = 3, Texture2DMS = 4, Texture3D = 5, TextureCube = 6, Texture1DArray = 7, Texture2DArray = 8, Texture2DMSArray = 9,
    TextureCubeArray = 10, RawBuffer = 11, StructuredBuffer = 12,
};

enum class ReturnType : uint32_t { None = 0, Unorm = 1, Snorm = 2, Sint = 3, Uint = 4, Float = 5, Mixed = 6 };

// System values as the token stream numbers them (D3D10_SB_NAME).
enum class SystemValue : uint32_t {
    None = 0, Position = 1, ClipDistance = 2, CullDistance = 3, RenderTargetArrayIndex = 4, ViewportArrayIndex = 5, VertexId = 6, PrimitiveId = 7, InstanceId = 8,
    IsFrontFace = 9, SampleIndex = 10,
};

enum class Interpolation : uint32_t { Undefined = 0, Constant = 1, Linear = 2, LinearCentroid = 3, NoPerspective = 4, NoPerspectiveCentroid = 5, LinearSample = 6, NoPerspectiveSample = 7 };

struct Operand;
struct OperandIndex {
    uint32_t offset = 0;              // the constant part
    std::vector<Operand> relative;    // empty, or one operand (one component selected) that is added to the constant part
};

struct Operand {
    OperandType type = OperandType::Null;
    uint8_t components = 0;           // 0, 1 or 4
    uint8_t mask = 0;                 // destination: bit 0 = x ... bit 3 = w
    std::array<uint8_t, 4> swizzle{0, 1, 2, 3};
    bool is_select1 = false;          // the operand names one component (swizzle[0], repeated)
    bool negate = false, absolute = false;
    std::array<uint32_t, 4> immediate{};
    std::vector<OperandIndex> index;  // 0 to 3 dimensions
};

struct Instruction {
    Op op = Op::nop;
    uint32_t token = 0;               // the first token, for the opcode specific controls
    uint32_t offset = 0;              // position in the program, in 32-bit words (error messages)
    bool saturate = false;
    bool test_nonzero = false;        // if, breakc, discard ...
    std::array<int8_t, 3> texel_offset{};
    std::vector<Operand> operands;
    std::vector<uint32_t> extra;      // the plain numbers that follow the operands of a declaration
    std::vector<uint32_t> data;       // customdata of class 3: the immediate constant buffer
};

struct SignatureElement {
    std::string semantic;
    uint32_t semantic_index = 0;
    uint32_t system_value = 0;        // D3D_NAME
    uint32_t component_type = 0;      // 1 uint, 2 int, 3 float
    uint32_t reg = 0;                 // 0xffffffff: not in a register (depth, coverage)
    uint8_t mask = 0;                 // components of the register that belong to the element
    uint8_t used_mask = 0;            // input: components that are read; output: components that are never written
    uint32_t stream = 0;
};

struct Shader {
    ShaderKind kind = ShaderKind::Pixel;
    uint32_t major = 0, minor = 0;
    std::vector<SignatureElement> inputs, outputs;
    std::vector<Instruction> instructions;    // declarations included, in program order
    uint32_t skipped_blocks = 0;              // unknown custom-data blocks
};

struct ParseResult { bool ok = false; std::string error; };

// Size in bytes the container says it has, 0 when `bytes` does not start with one (it may be followed by other data).
size_t container_size(std::span<const std::byte> bytes);
ParseResult parse(std::span<const std::byte> bytes, Shader& out);

}  // namespace nue::d3d11x::dxbc
