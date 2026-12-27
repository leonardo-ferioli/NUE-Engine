// The console's shader programs (R700 microcode) -> SPIR-V. The microcode alone does not say everything: what the registers add is in the keys.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/wiiu/gfx/latte.hpp"

#include <array>
#include <compare>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::wiiu::latte {

struct Fetch { uint8_t semantic = 0, buffer = 0; uint32_t offset = 0; uint8_t format = 0, number = 0 /* 0 normalised, 1 integer, 2 scaled */, endian = 0; bool is_signed = false, per_instance = false;
    std::array<uint8_t, 4> select{0, 1, 2, 3}; auto operator<=>(const Fetch&) const = default; };
// GX2InitFetchShaderEx makes real microcode, so that vertex layouts have one source whoever made them.
struct AttribStream { uint32_t location, buffer, offset, format, type, divisor, mask, endian; };
std::vector<uint8_t> make_fetch_shader(std::span<const AttribStream> streams);
bool read_fetch_shader(std::span<const uint8_t> code, std::vector<Fetch>& out, std::string* error);

struct ShaderKey {
    d3d11x::Stage stage = d3d11x::Stage::Vertex;
    std::vector<uint32_t> code;                                  // little-endian words, as the processor reads them
    std::vector<Fetch> fetch;                                    // vertex
    std::array<uint32_t, 32> semantics{};                        // vertex: SQ_VTX_SEMANTIC_n. Pixel: SPI_PS_INPUT_CNTL_n
    std::array<uint32_t, 10> outputs{};                          // SPI_VS_OUT_ID_n
    uint32_t input_control[2] = {}, output_control = 0, export_control = 0, alpha_test = 0, primitive = 0;
    std::array<uint8_t, 16> textures{};                          // dimension and kind of number of each unit the program reads
    bool uniform_registers = false;                              // GX2 shader mode 0
    auto operator<=>(const ShaderKey&) const = default;
};
struct Translated { d3d11x::TranslatedShader shader; std::string error; };
Translated translate(const ShaderKey& key);
std::string disassemble(std::span<const uint32_t> code);

}  // namespace nue::legacy::wiiu::latte
