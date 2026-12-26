// Textures of GameCube and Wii: tiles of 32 bytes (64 for RGBA8), big-endian. Decoded to R8G8B8A8, or to BC1 for CMPR.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::dol::gx {

enum class TextureFormat : uint32_t { I4 = 0, I8 = 1, IA4 = 2, IA8 = 3, RGB565 = 4, RGB5A3 = 5, RGBA8 = 6, C4 = 8, C8 = 9, C14X2 = 10, CMPR = 14 };
enum class PaletteFormat : uint32_t { IA8 = 0, RGB565 = 1, RGB5A3 = 2 };

struct TextureInfo { uint32_t tile_width, tile_height, tile_bytes; };
TextureInfo info(TextureFormat format);
uint32_t texture_bytes(TextureFormat format, uint32_t width, uint32_t height, uint32_t levels = 1);         // whole tiles, all levels one after the other

// One level. `palette`: big-endian 16-bit entries. `out`: width * height * 4 bytes, rows from the top. false: `data` is too short.
bool decode(TextureFormat format, uint32_t width, uint32_t height, std::span<const uint8_t> data, std::span<const uint8_t> palette, PaletteFormat palette_format, std::span<uint8_t> out);
bool decode_bc1(uint32_t width, uint32_t height, std::span<const uint8_t> cmpr, std::span<uint8_t> out);    // 8 bytes a block, for a sampler. Its blends differ slightly from the console's

// The other way, for copies of the frame buffer that the game reads: the formats of the copy (BP 0x52).
enum class CopyFormat : uint32_t { R4 = 0, R8 = 1, RA4 = 2, RA8 = 3, RGB565 = 4, RGB5A3 = 5, RGBA8 = 6, A8 = 7, R8x = 8, G8 = 9, B8 = 10, RG8 = 11, GB8 = 12 };
bool encode(CopyFormat format, bool intensity, uint32_t width, uint32_t height, std::span<const uint8_t> rgba, std::span<uint8_t> out);
bool encode_xfb(uint32_t width, uint32_t height, std::span<const uint8_t> rgba, std::span<uint8_t> yuyv);

}  // namespace nue::legacy::dol::gx
