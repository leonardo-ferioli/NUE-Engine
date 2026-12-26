// Shaders: the GPU's machine code (GCN, "Southern Islands" encoding with the additions of "Sea Islands") read, and written again as SPIR-V. No dependency on the console:
// target nue::legacy_ps4_gcn, which a tool can link too. Public description of the code: AMD's instruction set manual.
//
//   gcn::Program program;       gcn::decode(words, program, error)                         gcn/decode.cpp
//   gcn::BinaryInfo info;       gcn::find_binary_info(words, info)                         gcn/binary_info.cpp       hash, length, what the registers hold
//   gcn::Attributes fetch;      gcn::read_fetch_shader(words, fetch, error)                gcn/fetch_shader.cpp      where a vertex shader's inputs come from
//   gcn::Translated out;        gcn::translate(program, options, out, error)               gcn/spirv/
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/ps4/gfx/registers.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::ps4::gcn {

using gpu::ShaderStage;

// ---------------------------------------------------------------------------------------------------- code
enum class Encoding : uint8_t { Sop2, Sopk, Sop1, Sopc, Sopp, Smrd, Vop2, Vop1, Vopc, Vop3a, Vop3b, Vintrp, Ds, Flat, Mubuf, Mtbuf, Mimg, Exp };
struct Operand {
    // The 9-bit numbering of the encodings: 0-103 scalar registers, 104-107 flat scratch and xnack, 106 vcc_lo, 107 vcc_hi, 124 m0, 126 exec_lo, 127 exec_hi, 128-208
    // small integers, 240-248 small floats, 251 vccz, 252 execz, 253 scc, 255 a literal, 256-511 vector registers.
    uint16_t code = 0;
    uint8_t words = 1;                                   // 2 for 64-bit operands, up to 16 for descriptors
    bool negate = false, absolute = false;
    bool vector() const { return code >= 256; }
    unsigned index() const { return code >= 256 ? code - 256u : code; }
};
struct Instruction {
    uint32_t offset = 0;                                 // in words, from the start of the program
    uint8_t length = 1;                                  // in words, with the literal
    Encoding encoding = Encoding::Sopp;
    uint16_t opcode = 0;                                 // of its encoding: opcodes.hpp. VOP2, VOP1 and VOPC keep their own number when they are written as VOP3
    uint8_t sources = 0;
    Operand destination, second_destination, source[4];
    uint32_t literal = 0;
    uint32_t raw[2] = {};                                // the fields the encodings of memory, images and exports have: fields.hpp reads them
    uint8_t output_modifier = 0;                         // 0 none, 1 times 2, 2 times 4, 3 half
    bool clamp = false;
    uint32_t target = ~0u;                               // Sopp branches: offset in words
};
struct Program { std::vector<Instruction> code; uint32_t words = 0; };
// Decodes from the first word to the s_endpgm (or s_setpc_b64) that no branch passes over. False for an encoding that does not exist.
bool decode(std::span<const uint32_t> words, Program& out, std::string& error);
std::string text_of(const Instruction& i);

// ---------------------------------------------------------------------------------------------------- what comes with the code
struct UsageSlot { uint8_t type, api_slot, first_register, flags; };
struct BinaryInfo { uint64_t hash = 0; uint32_t crc = 0, code_bytes = 0, kind = 0; bool resource_table = false; std::vector<UsageSlot> slots; };
bool find_binary_info(std::span<const uint32_t> words, BinaryInfo& out);           // false: the program does not begin as the console's compiler writes them

struct Attribute {                                       // one vertex attribute, as the routine that the SDK made for it loads it
    uint8_t first_register = 0, components = 0;          // vector registers it fills
    uint16_t descriptor = 0;                             // the V#: words from the start of the table of vertex buffers
    uint8_t table_register = 0;                          // user data register that holds the table's address
    uint32_t offset = 0;                                 // bytes, on top of the descriptor's address
    bool per_instance = false; uint8_t step_register = 0;                      // per instance: 0, or which of the two step rates divides
    uint8_t data_format = 0, number_format = 0;          // of a typed load; 0: the descriptor's
};
using Attributes = std::vector<Attribute>;
bool read_fetch_shader(std::span<const uint32_t> words, Attributes& out, std::string& error);

// ---------------------------------------------------------------------------------------------------- translation
// How to find a descriptor or a constant when a draw is made. The user data registers of the stage are values; `path` empty: the descriptor is in them, from
// `user_register` on. Else they hold a pointer, and each entry of `path` is an offset in bytes: load the pointer there, and at the last one the descriptor.
struct ResourcePlace { uint8_t user_register = 0; std::vector<uint32_t> path; bool operator==(const ResourcePlace&) const = default; };
enum class ResourceClass : uint8_t { ConstantBuffer, Buffer, StorageBuffer, Texture, StorageTexture, Sampler };
struct ResourceUse {
    ResourceClass kind = ResourceClass::Buffer;
    ResourcePlace place;
    uint32_t slot = 0;                                   // the number it has in TranslatedShader::bindings: b#, t#, s# or u#
    gpu::ShaderStage stage = gpu::ShaderStage::Pixel;
    uint8_t dimension = 0;                               // textures: descriptors.hpp, TextureType the code samples it as
    bool written = false, atomic = false, comparison = false, typed = false;   // typed: buffer_load_format; the format is the descriptor's, so it is part of the options
    // ConstantBuffer only: not 0 when the code reads numbers straight through a pointer (s_load_dword). `place` then leads to the pointer, not to a descriptor, and these are the bytes
    // from there that the code can reach; whoever draws binds that piece of memory (a BufferDescriptor with that address, stride 0 and `records` = pointer_bytes).
    uint32_t pointer_bytes = 0;
};
// What of the state changes the translation. Two draws with equal options and equal code can use the same result: hash and compare it.
struct TranslateOptions {
    ShaderStage stage = ShaderStage::Pixel;
    uint32_t resource2 = 0;                              // RSRC2: how many user data registers, which system values come after them
    uint32_t resource1 = 0;                              // RSRC1: float mode (rounding, denormals, dx10 clamp)
    // vertex
    Attributes attributes;                               // of the fetch shader, with the formats of the descriptors filled in
    uint32_t position_format = 0, vertex_output_control = 0;                   // SPI_SHADER_POS_FORMAT, PA_CL_VS_OUT_CNTL
    // pixel
    uint32_t input_enable = 0, input_address = 0;        // SPI_PS_INPUT_ENA, SPI_PS_INPUT_ADDR
    std::array<uint32_t, 32> input_control{};            // SPI_PS_INPUT_CNTL: which parameter, flat, default
    uint32_t input_count = 0;
    uint32_t color_format = 0, depth_format = 0, shader_control = 0;           // SPI_SHADER_COL_FORMAT, SPI_SHADER_Z_FORMAT, DB_SHADER_CONTROL
    std::array<uint8_t, 8> target_swizzle{};             // component swap of each colour target
    // compute
    std::array<uint32_t, 3> group_size{1, 1, 1};
    // formats that typed buffers and storage images have at this draw, by ResourceUse index of a first translation; empty: not known yet
    std::vector<std::pair<uint8_t, uint8_t>> buffer_formats;
    nue::d3d11x::TranslateOptions limits;                // of the renderer
    bool operator==(const TranslateOptions& o) const;
};
struct Translated {
    nue::d3d11x::TranslatedShader shader;                // SPIR-V and its bindings, as Gpu::create_shader takes it
    std::vector<ResourceUse> resources;
    uint32_t user_data_slot = 0;                         // b#: a constant buffer with the sixteen user data registers of the draw, for what the code reads of them as numbers
    bool reads_user_data = false;
    uint32_t parameters_written = 0;                     // vertex: bit n, parameter n is exported
};
bool translate(const Program& program, const TranslateOptions& options, Translated& out, std::string& error);

}  // namespace nue::legacy::ps4::gcn
