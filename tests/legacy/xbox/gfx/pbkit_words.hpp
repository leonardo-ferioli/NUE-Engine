// The words that pbkit gives to the chip once it runs: the objects of the subchannels, what the 3D class remembers, the picture that is drawn into, the end of a frame. Origin
// and licence as in pbkit_interrupts.hpp.
#pragma once
#include "pbkit_program.hpp"

namespace xbox_test {

// Subchannel 2 copies memory, 3 copies rectangles, 4 names their surfaces, 0 draws. The first of them makes the chip ask for the channel's context.
inline void bind_objects(PbkitProgram& p) {
    p.push(2, 0x000, {14});
    p.push(3, 0x000, {16});
    p.push(4, 0x000, {17});
    p.push(0, 0x000, {13});
    p.push(2, 0x180, {7});
    p.push(3, 0x19C, {17});
    p.push(3, 0x2FC, {3});
    p.push(4, 0x184, {3, 11});
    p.end();
    p.push(0, 0x180, {2, 3, 3});                                    // notes, textures from either object
    p.push(0, 0x190, {4, 9, 10, 3, 3, 8});                          // state, colour, depth, vertices from either object, semaphore
    p.push(0, 0x1A8, {12});                                         // reports
    p.push(0, 0x1D6C, {0});
    p.end();
}

inline void set_defaults(PbkitProgram& p) {
    const uint32_t one = bits(1.0f);
    p.push(0, 0x9FC, {1});
    p.push(0, 0xA50, {0, 0, 0, one});
    p.push(0, 0x16BC, {1});
    p.push(0, 0x1E70, {0});
    p.push(0, 0x1E78, {0x00210000});
    p.push(0, 0x1D80, {0});
    p.push(0, 0x1E68, {0x7F800000});
    p.push(0, 0x1D78, {1});
    p.end();
    for (uint32_t n = 0; n < 4; ++n) p.push(0, 0x840 + 0x40 * n, {one, 0, 0, 0, 0, one, 0, 0, 0, 0, one, 0, 0, 0, 0, one});
    p.push(0, 0x9D0, {0, 0, one, 0});
    p.push(0, 0x1EA4, {0x3C});
    p.push(0, 0xB80, {0, bits(0.5f), one, bits(2.0f), bits(-1.0f), 0, one, bits(2.0f), 0, 0, bits(-1.0f), 0});
    p.end();
}

// Two regions in tiles, the counters of the flips, the viewport, clipping.
inline void set_screen(PbkitProgram& p) {
    p.assign_tile(0, PbkitProgram::kPictures, 3 * PbkitProgram::kBufferBytes, PbkitProgram::kPitch, 0);
    p.assign_tile(1, PbkitProgram::kDepth, PbkitProgram::kBufferBytes, PbkitProgram::kPitch, 0x84000001);
    p.push(0, 0x120, {0, 1, 3});
    p.end();
    const float w = PbkitProgram::kWidth, h = PbkitProgram::kHeight, deepest = 16777215.0f;
    p.push(0, 0xA20, {bits(0.53125f + 0.5f * w), bits(0.53125f + 0.5f * h), 0, 0});
    p.push(0, 0xAF0, {bits(0.5f * w), bits(-0.5f * h), bits(deepest), 0});
    p.push(0, 0x394, {0, bits(deepest)});
    p.end();
    p.push(0, 0x1E94, {4});
    p.end();
    p.push(0, 0x2B4, {0});
    for (uint32_t n = 0; n < 8; ++n) {
        p.push(0, 0x2C0 + 4 * n, {(PbkitProgram::kWidth - 1) << 16});
        p.push(0, 0x2E0 + 4 * n, {(PbkitProgram::kHeight - 1) << 16});
    }
    p.end();
}

inline void set_states(PbkitProgram& p) {
    static constexpr uint32_t kSimple[][2] = {
        {0x354, 0x203}, {0x33C, 0x207}, {0x304, 0}, {0x300, 0}, {0x340, 0}, {0x344, 1}, {0x348, 0}, {0x35C, 1}, {0x310, 0}, {0x37C, 0x1D01}, {0x358, 0x01010101}, {0x374, 0x1E00},
        {0x378, 0x1E00}, {0x364, 0x207}, {0x368, 0}, {0x36C, ~0u}, {0x360, ~0u}, {0x350, 0x8006}, {0x34C, 0}, {0x9F8, 4}, {0x384, 0}, {0x388, 0}, {0x330, 0}, {0x334, 0}, {0x338, 0}};
    for (const auto& s : kSimple) p.push(0, s[0], {s[1]});
    p.end();
    p.push(0, 0x328, {0});
    p.push(0, 0x2A4, {0});
    p.push(0, 0x2A8, {0});
    p.push(0, 0x38C, {0x1B02, 0x1B02});
    static constexpr uint32_t kMore[][2] = {{0x3A4, 0}, {0x370, 0x1E00}, {0x3A0, 0x900}, {0x308, 1}, {0x39C, 0x405}, {0x17BC, 0}};
    for (const auto& s : kMore) p.push(0, s[0], {s[1]});
    p.push(0, 0x320, {0, 0});
    p.push(0, 0x1D7C, {0xFFFF0001});
    p.push(0, 0x1E6C, {0});
    p.push(0, 0x380, {8});
    // What has no method the program does itself, when the chip gets there: a parameter of NOP that interrupts, and two values through the clear registers.
    p.push(0, 0x110, {0});
    p.push(0, 0x1D8C, {1});
    p.push(0, 0x100, {0xBAA});
    p.push(0, 0x1D84, {3});
    p.push(0, 0x110, {0});
    p.push(0, 0x1D8C, {0x400094, 4});
    p.push(0, 0x100, {0xB2A});
    p.push(0, 0x1D8C, {0x400B80, 0x45EAD10E & ~0x18100000u});
    p.push(0, 0x100, {0xB2A});
    p.end();
    for (uint32_t s = 0; s < 4; ++s) p.push(0, 0x1B0C + 0x40 * s, {0});
    for (uint32_t s = 0; s < 4; ++s) {
        if (s) for (uint32_t n = 0; n < 6; ++n) p.push(0, 0x1B28 + 0x40 * s + 4 * n, {0});
        p.push(0, 0x3C0 + 0x10 * s, {0, 0, 0});
        p.push(0, 0x1B24 + 0x40 * s, {0});
        p.push(0, 0xAE0 + 4 * s, {0});
    }
    p.end();
}

// A memory object is changed when the chip has done everything that still means the old one: by the program, at the place in the pushbuffer where it belongs.
inline void change_object(PbkitProgram& p, uint32_t handle, uint32_t address, uint32_t limit) {
    const uint32_t at = 0x700000 + (p.object(handle) << 4);
    const std::pair<uint32_t, uint32_t> words[] = {{at + 8, address | 3}, {at + 12, address | 3}, {at, 0xB03D}, {at + 4, limit}};
    p.push(0, 0x110, {0});
    for (const auto& [where, value] : words) {
        p.push(0, 0x1D8C, {where, value});
        p.push(0, 0x100, {0xB2A});
    }
}

inline void draw_into(PbkitProgram& p, uint32_t picture, bool depth_too) {
    constexpr uint32_t kPitch = PbkitProgram::kPitch, kLast = PbkitProgram::kBufferBytes - 1;
    change_object(p, 9, picture, kLast);
    p.push(0, 0x194, {9});
    p.end();
    change_object(p, 11, picture, kLast);
    p.push(4, 0x188, {11});
    p.end();
    if (depth_too) {
        change_object(p, 10, PbkitProgram::kDepth, kLast);
        p.push(0, 0x198, {10});
        p.push(0, 0x30C, {1});
        p.push(0, 0x32C, {1});
        p.end();
    }
    p.push(0, 0x20C, {kPitch << 16 | kPitch, 0, 0});
    p.push(0, 0x200, {PbkitProgram::kWidth << 16, PbkitProgram::kHeight << 16});
    p.push(0, 0x290, {0x00110001});
    p.push(0, 0x208, {0x128});                                      // lines one after the other, 24 bits of depth with 8 of stencil, 32 bits of colour
    p.end();
}

inline void clear_depth(PbkitProgram& p) {
    p.push(0, 0x1D98, {(PbkitProgram::kWidth - 1) << 16, (PbkitProgram::kHeight - 1) << 16});
    p.push(0, 0x1D8C, {0xFFFFFF00, 0, 3});
    p.end();
}

// The frame is done; the program hears of it, shows it at a blank, and goes on with the next picture.
inline void finish_frame(PbkitProgram& p) {
    p.push(0, 0x12C, {0});
    p.push(0, 0x100, {0});
    p.push(0, 0x110, {0});
    p.push(0, 0x1D8C, {p.back});
    p.push(0, 0x100, {0xFAB});
    p.end();
    p.back = (p.back + 1) % 3;
    draw_into(p, p.buffers[p.back], false);
}

}  // namespace xbox_test
