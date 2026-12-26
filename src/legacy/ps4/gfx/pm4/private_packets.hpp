// Packets that only this layer writes and reads. libSceGnmDriver has functions that fill in a buffer of the title's with what the console's driver would have written; the
// title then adds a fixed number of words to its own write pointer. Where that is an ordinary packet (a draw, a register write) the layer writes the ordinary packet. For
// the rest it writes one of these: a type 3 NOP, which any reader of the stream skips, whose first word says what it is. driver/ writes them, pm4/ carries them out.
#pragma once
#include <cstdint>
#include <span>

namespace nue::legacy::ps4::gpu {

enum class PrivatePacket : uint32_t {
    DefaultDrawState = 0x4E55E001,       // word 1: which of the driver's versions (0, 175, 200, 350). Every register back to the driver's defaults (pm4/defaults.cpp)
    DefaultContextState = 0x4E55E002,    // word 1: 0 or 400. The context registers only
    DefaultDispatchState = 0x4E55E003,   // the compute registers
    EmbeddedVertexShader = 0x4E55E004,   // word 1: the driver's number of the shader (0: a triangle over the whole target), word 2: the modifier of its registers
    EmbeddedPixelShader = 0x4E55E005,    // word 1: 0 nothing, 1 a solid colour from user data
    WaitFlipDone = 0x4E55E006,           // words 1 and 2: video out handle, buffer. The stream goes on when that buffer is no longer waiting to be shown
};
constexpr uint32_t nop_header(uint32_t words_in_all) { return 3u << 30 | ((words_in_all - 2) & 0x3FFF) << 16 | 0x10u << 8; }

// Fills all of `out` (two words or more) with one such packet: header, number, arguments, and zeros up to the end.
inline void write_private(std::span<uint32_t> out, PrivatePacket what, uint32_t a = 0, uint32_t b = 0) {
    for (uint32_t& w : out) w = 0;
    out[0] = nop_header(static_cast<uint32_t>(out.size()));
    out[1] = static_cast<uint32_t>(what);
    if (out.size() > 2) out[2] = a;
    if (out.size() > 3) out[3] = b;
}
inline void write_nop(std::span<uint32_t> out) {
    for (uint32_t& w : out) w = 0;
    if (out.size() == 1) out[0] = 2u << 30;                  // a type 2 packet: one word of filler
    else if (!out.empty()) out[0] = nop_header(static_cast<uint32_t>(out.size()));
}

}  // namespace nue::legacy::ps4::gpu
