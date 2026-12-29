// The console's shader programs (R700 microcode) -> SPIR-V. The microcode alone does not say everything: what the registers add is in the keys.
//
//   ShaderKey key;
//   key.stage = d3d11x::Stage::Vertex;
//   key.code = words;                                    // of the program, from the first control flow instruction to the last clause
//   read_fetch_shader(fetch_program, key.fetch, &error);
//   key.semantics[0] = 0;                                // SQ_VTX_SEMANTIC_n: the attribute with this semantic comes in R1, the next in R2 ...
//   trim(key);                                           // what this program does not look at is cleared: fewer programs in the cache
//   Translated t = translate(key);                       // t.error says what it cannot do; else t.shader.spirv, and what to bind where
//
// What the translated programs expect of the renderer is in src/legacy/wiiu/gfx/shaders/README.md.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/d3d11x/types.hpp"
#include "nue_legacy/wiiu/gfx/latte.hpp"

#include <array>
#include <compare>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::wiiu::latte {

constexpr uint32_t kUniformBlockId = 128, kAttributeBufferId = 160;      // buffers as fetches number them: 16 uniform blocks, 16 attribute buffers

struct Fetch { uint8_t semantic = 0, buffer = 0; uint32_t offset = 0; uint8_t format = 0, number = 0 /* 0 normalised, 1 integer, 2 scaled */, endian = 0; bool is_signed = false, per_instance = false;
    std::array<uint8_t, 4> select{0, 1, 2, 3};
    uint8_t step = 0;                                            // with per_instance: 3 a new value for each instance, 1 and 2 as often as VGT_INSTANCE_STEP_RATE_0 and _1 say
    bool to_register = false;                                    // `semantic` is a register of the vertex program (a fetch shader that GX2 did not write)
    bool no_zero = false;                                        // signed normalised numbers without a 0: (2n + 1) / (2^bits - 1)
    auto operator<=>(const Fetch&) const = default; };
// GX2InitFetchShaderEx makes real microcode, so that vertex layouts have one source whoever made them.
struct AttribStream { uint32_t location, buffer, offset, format, type, divisor, mask, endian; };
std::vector<uint8_t> make_fetch_shader(std::span<const AttribStream> streams);
uint32_t fetch_shader_bytes(uint32_t attributes);                // GX2CalcFetchShaderSizeEx, without tessellation: never less than what make_fetch_shader gives
std::array<uint32_t, 2> fetch_shader_divisors(std::span<const AttribStream> streams);    // the two step rates that its program relies on; 0 where it needs none
bool read_fetch_shader(std::span<const uint8_t> code, std::vector<Fetch>& out, std::string* error);

// What ShaderKey::textures says of a unit: SQ_TEX_DIM of its resource, and the numbers in it.
enum TextureKey : uint8_t {
    kTexture1D = 0, kTexture2D = 1, kTexture3D = 2, kTextureCube = 3, kTexture1DArray = 4, kTexture2DArray = 5, kTextureMsaa = 6, kTextureMsaaArray = 7,
    kTextureFloat = 0, kTextureUint = 8, kTextureSint = 16,
};

// A geometry program does not see vertices: the vertex program writes what it needs into a ring, a second program copies what the geometry program wrote into another ring to the
// exports. All sizes in words, as in the registers.
struct Rings {
    uint32_t vertex_item = 0;                                    // SQ_ESGS_RING_ITEMSIZE: one vertex. Not 0 in a vertex program's key: it feeds a geometry program
    uint32_t geometry_item = 0;                                  // SQ_GSVS_RING_ITEMSIZE: all vertices of one run
    uint32_t geometry_vertex = 0;                                // SQ_GS_VERT_ITEMSIZE: one of them
    uint32_t output = 0;                                         // VGT_GS_OUT_PRIM_TYPE: 0 points, 1 line strips, 2 triangle strips
    std::vector<uint32_t> copy;                                  // the second program
    auto operator<=>(const Rings&) const = default;
};
// Writing vertices to memory. The renderer has no such call, so that the vertex program runs as a compute program (stage Compute) that writes buffers.
struct StreamOut {
    uint32_t buffers = 0;                                        // VGT_STRMOUT_BUFFER_EN: a bit for each of the four
    std::array<uint32_t, 4> strides{};                           // VGT_STRMOUT_VTX_STRIDE_n, words
    std::array<uint32_t, 16> attribute_strides{};                // bytes from one vertex to the next in each attribute buffer
    bool indexed = false;                                        // a buffer of 32-bit indices says which vertices, in the order they are written
    auto operator<=>(const StreamOut&) const = default;
};

struct ShaderKey {
    d3d11x::Stage stage = d3d11x::Stage::Vertex;
    std::vector<uint32_t> code;                                  // little-endian words, as the processor reads them
    std::vector<Fetch> fetch;                                    // vertex
    std::array<uint32_t, 32> semantics{};                        // vertex: SQ_VTX_SEMANTIC_n, 0xFF where there is none. Pixel: SPI_PS_INPUT_CNTL_n
    std::array<uint32_t, 10> outputs{};                          // SPI_VS_OUT_ID_n, in the pixel program's key too: what its inputs are matched with
    uint32_t input_control[2] = {};                              // pixel: SPI_PS_IN_CONTROL_0 and _1
    uint32_t output_control = 0;                                 // vertex, geometry: PA_CL_VS_OUT_CNTL. Pixel: CB_SHADER_MASK
    uint32_t export_control = 0;                                 // pixel: DB_SHADER_CONTROL
    uint32_t alpha_test = 0;                                     // pixel: SX_ALPHA_TEST_CONTROL. The reference value is in LayerConstants
    uint32_t primitive = 0;                                      // GX2PrimitiveMode (VGT_PRIMITIVE_TYPE). Vertex: 1, points, writes their size. Geometry: what comes in. Pixel: 1, points
    std::array<uint8_t, 16> textures = all_2d();                 // dimension and kind of number of each unit the program reads: TextureKey
    bool uniform_registers = false;                              // GX2 shader mode 0

    std::array<uint32_t, 2> step_rates{};                        // vertex: VGT_INSTANCE_STEP_RATE_0 and _1
    uint32_t registers = 0;                                      // NUM_GPRS of SQ_PGM_RESOURCES_*: how far an indexed register may be. 0: not known, all of them
    uint32_t clip_control = 0;                                   // vertex, geometry: PA_CL_CLIP_CNTL
    uint32_t interpolation = 1;                                  // pixel: SPI_INTERP_CONTROL_0
    uint32_t color_control = 0;                                  // pixel: CB_COLOR_CONTROL
    std::array<uint8_t, 8> targets{};                            // pixel: numbers of each colour target: 0 float or normalised, 1 unsigned, 2 signed integers
    Rings rings;                                                 // geometry, and a vertex program that feeds one
    StreamOut stream;                                            // stage Compute

    auto operator<=>(const ShaderKey&) const = default;
    static constexpr std::array<uint8_t, 16> all_2d() { std::array<uint8_t, 16> t{}; for (uint8_t& u : t) u = kTexture2D; return t; }
};
void trim(ShaderKey& key);                                       // clears registers and bits that make no difference to the program

// What the translated programs read besides the game's own constants: state that changes without a new program. The buffer for the slot of kind Layer.
struct LayerConstants {
    uint32_t base_vertex = 0, first_instance = 0;                // of the draw: the console counts without them
    float alpha_reference = 0;                                   // SX_ALPHA_REF
    float point_size = 1;                                        // in console pixels, for points whose program does not say
    float pixel_scale[2] = {1, 1};                               // console pixels for one real pixel: 0.5 when it renders at twice the size
    uint32_t booleans = 0;                                       // SQ_BOOL_CONST of the stage
    uint32_t stream_first = 0;                                   // stage Compute: the first vertex (or place in the index buffer) ...
    uint32_t stream_count = 0;                                   // ... how many ...
    uint32_t stream_instance = 0;                                // ... of which instance ...
    uint32_t reserved[2] = {};
    uint32_t stream_offset[4] = {};                              // ... and where each buffer goes on, in words
    uint32_t loops[32] = {};                                     // SQ_LOOP_CONST_n of the stage
};
static_assert(sizeof(LayerConstants) == 192);

struct ConstantUse {
    enum Kind : uint8_t { UniformBlock, UniformRegisters, Layer };       // block `index` as it is in the game's memory (little-endian); the 256 registers of the stage; LayerConstants
    Kind kind = UniformBlock;
    uint8_t index = 0, slot = 0;
    uint32_t bytes = 0;                                          // how much the program may read
    bool operator==(const ConstantUse&) const = default;
};
struct SamplerUse { uint8_t sampler = 0, slot = 0; bool comparison = false; bool operator==(const SamplerUse&) const = default; };    // one sampler has two slots when it is used both ways
struct BufferUse {                                               // stage Compute: raw storage buffers
    enum Kind : uint8_t { Attributes, Indices, Stream };
    Kind kind = Attributes;
    uint8_t index = 0, slot = 0;                                 // slot: of the resources (t#) for the first two, of the written ones (u#) for Stream
    bool operator==(const BufferUse&) const = default;
};

struct Translated {
    d3d11x::TranslatedShader shader; std::string error;
    std::vector<d3d11x::Attribute> attributes;                   // vertex: the input layout. Raw words: vertex data stays as the game wrote it, the program swaps and unpacks
    std::vector<ConstantUse> constants;
    std::vector<SamplerUse> samplers;                            // textures have the slot of their unit
    std::vector<BufferUse> buffers;
};
Translated translate(const ShaderKey& key);
Translated translate(const ShaderKey& key, const d3d11x::TranslateOptions& options);     // limits and extensions of the graphics card
std::string disassemble(std::span<const uint32_t> code);

}  // namespace nue::legacy::wiiu::latte
