// The registers of the graphics processor of GameCube and Wii, as the stream wrote them. This is the state of the console, raw: the parts of the module (vertices,
// textures, shaders, renderer) read their bits from here, each with the names of its own header.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace nue::legacy::dol::gx {

struct State {
    // CP: how a vertex is read
    uint32_t matrix_index_a = 0, matrix_index_b = 0;                // 0x30, 0x40
    uint32_t descriptor_low = 0, descriptor_high = 0;               // 0x50, 0x60
    std::array<uint32_t, 8> format_a{}, format_b{}, format_c{};     // 0x70, 0x80, 0x90 + format
    std::array<uint32_t, 16> array_base{}, array_stride{};          // 0xA0, 0xB0 + array: 0 position, 1 normal, 2-3 colours, 4-11 coordinates, 12-15 for indexed XF loads
    // XF: transform and light. The matrices are floats, stored as their bits
    std::array<uint32_t, 0x100> position_matrices{};                // 0x000: rows of 4
    std::array<uint32_t, 0x60> normal_matrices{};                   // 0x400: rows of 3
    std::array<uint32_t, 0x100> post_matrices{};                    // 0x500: rows of 4
    std::array<uint32_t, 0x80> lights{};                            // 0x600: 8 of 16 words
    std::array<uint32_t, 0x58> xf{};                                // 0x1000 + n
    // BP: everything from the set-up of triangles to the frame buffer. 24 bits each
    std::array<uint32_t, 0x100> bp{};
    // TEV registers have two banks behind the same addresses (0xE0-0xE7): bit 23 of the value chooses
    std::array<uint32_t, 8> tev_registers{}, tev_constants{};

    uint32_t xf_register(uint32_t address) const { return address - 0x1000 < xf.size() ? xf[address - 0x1000] : 0; }
    static float number(uint32_t bits) { float f; std::memcpy(&f, &bits, sizeof f); return f; }
};

// What a write changed, so that nothing is worked out twice.
enum Change : uint32_t {
    kVertexFormat = 1, kMatrices = 2, kLights = 4, kTransform = 8 /* viewport, projection, clip */, kTexgen = 16, kTev = 32, kTevColors = 64, kTextures = 128, kPalettes = 256,
    kBlend = 512, kDepth = 1024, kScissor = 2048, kFog = 4096, kAll = 0xFFFFFFFF,
};

}  // namespace nue::legacy::dol::gx
