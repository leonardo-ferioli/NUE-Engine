// Class 0x39: lines of bytes from one place of memory to another. The game's Direct3D moves vertex buffers and textures with it, programs without the SDK everything.
#include "fifo/two_d.hpp"

#include "device/chip.hpp"

namespace nue::legacy::xbox::gfx {

// Both may be the same memory, one over the other: line after line, each of them read whole before it is written, from the end that the copy does not overwrite first.
bool TwoD::copy_lines(uint32_t source, uint32_t source_pitch, uint32_t destination, uint32_t destination_pitch, uint32_t bytes, uint32_t lines) {
    const PhysicalMemory& ram = chip_.host.ram();
    std::vector<uint8_t> line(bytes);
    const bool backwards = destination > source;
    for (uint32_t n = 0; n < lines; ++n) {
        const uint32_t at = backwards ? lines - 1 - n : n;
        if (!ram.read(source + at * source_pitch, line.data(), bytes) || !ram.write(destination + at * destination_pitch, line.data(), bytes)) return false;
    }
    return true;
}

void TwoD::copy_memory() {
    const KelvinState::Dma in = memory(copy_source_), out = memory(copy_destination_);
    const uint32_t source = (in.base + get(kCopy, 0x30C)) & 0x07FFFFFF, destination = (out.base + get(kCopy, 0x310)) & 0x07FFFFFF, source_pitch = get(kCopy, 0x314), destination_pitch = get(kCopy, 0x318);
    const uint32_t bytes = get(kCopy, 0x31C), lines = get(kCopy, 0x320), format = get(kCopy, 0x324), step_in = format & 7, step_out = format >> 8 & 7;
    if (!bytes || !lines) return;
    if (!in.limit || !out.limit) return chip_.unknowns.once("a copy without its memory objects");
    DrawnMemory& drawn = chip_.front_end.drawn();
    const uint32_t reach_out = (lines - 1) * destination_pitch + bytes;
    const bool through_renderer = drawn.overlaps(source, (lines - 1) * source_pitch + bytes) || drawn.overlaps(destination, reach_out);
    if (step_in > 1 || step_out > 1) {
        // Every second or fourth byte of one of the two sides.
        const PhysicalMemory& ram = chip_.host.ram();
        if (through_renderer) {
            chip_.renderer.finish();
            chip_.unknowns.once("a copy that takes bytes apart touches memory that was drawn into: what it writes there is not seen by the renderer");
        }
        for (uint32_t y = 0; y < lines; ++y)
            for (uint32_t x = 0; x < bytes; ++x) {
                uint8_t byte;
                if (!ram.read(source + y * source_pitch + x * std::max(step_in, 1u), &byte, 1) || !ram.write(destination + y * destination_pitch + x * std::max(step_out, 1u), &byte, 1))
                    return chip_.unknowns.once("a copy from or to memory that is not there");
            }
        return;
    }
    if (through_renderer) {
        drawn.add(destination, reach_out);
        return chip_.renderer.blit({source, source_pitch, destination, destination_pitch, 1, 0, 0, 0, 0, bytes, lines, 3});         // as pixels of one byte
    }
    if (!copy_lines(source, source_pitch, destination, destination_pitch, bytes, lines)) chip_.unknowns.once("a copy from or to memory that is not there");
}

}  // namespace nue::legacy::xbox::gfx
