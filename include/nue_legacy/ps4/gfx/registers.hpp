// The registers of the GPU ("Sea Islands", the family of Direct3D 11.X's tiling.hpp), as packets set them: one array, indexed by address / 4. A draw reads what it needs.
// The numbers and the names are AMD's public ones; src/legacy/ps4/gfx/pm4/registers.hpp has the list the layer uses, made from AMD's headers (docs/THIRD_PARTY_PS4.md).
#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace nue::legacy::ps4::gpu {

inline constexpr uint32_t kConfigRegisters = 0x2000, kShaderRegisters = 0x2C00, kContextRegisters = 0xA000, kUserConfigRegisters = 0xC000;       // what the SET_*_REG packets count from

struct Registers {
    std::array<uint32_t, 0x10000> value{};
    uint32_t operator[](uint32_t index) const { return value[index & 0xFFFF]; }
    uint32_t field(uint32_t index, unsigned low, unsigned bits) const { return (*this)[index] >> low & (bits == 32 ? ~0u : (1u << bits) - 1); }
    float real(uint32_t index) const { const uint32_t v = (*this)[index]; float f; std::memcpy(&f, &v, 4); return f; }
};

// The programs. Each stage's block: address low, address high (the address is in units of 256 bytes), RSRC1, RSRC2, then sixteen user data registers.
enum class ShaderStage : uint8_t { Pixel, Vertex, Geometry, Export, Hull, Local, Compute };
constexpr uint32_t program_register(ShaderStage s) {
    constexpr uint32_t kFirst[] = {0x2C08, 0x2C48, 0x2C88, 0x2CC8, 0x2D08, 0x2D48, 0x2E0C};
    return kFirst[static_cast<unsigned>(s)];
}
constexpr uint32_t resource_register(ShaderStage s) { return s == ShaderStage::Compute ? 0x2E12 : program_register(s) + 2; }                     // RSRC1; RSRC2 follows
constexpr uint32_t user_data_register(ShaderStage s) { return s == ShaderStage::Compute ? 0x2E40 : program_register(s) + 4; }
inline uint64_t program_address(const Registers& r, ShaderStage s) { const uint32_t at = program_register(s); return (uint64_t(r[at + 1] & 0xFF) << 32 | r[at]) << 8; }

}  // namespace nue::legacy::ps4::gpu
