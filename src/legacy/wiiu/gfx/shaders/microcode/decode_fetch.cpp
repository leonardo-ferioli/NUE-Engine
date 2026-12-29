// Clauses that read textures and buffers: instructions of 16 bytes, of which the last four mean nothing.
#include "shaders/microcode/program.hpp"

namespace nue::legacy::wiiu::latte::microcode {

VertexFetch decode_vertex_fetch(const uint32_t* w) {
    VertexFetch f;
    f.op = uint8_t(bits(w[0], 0, 5));
    f.type = uint8_t(bits(w[0], 5, 2));
    f.whole_quad = bits(w[0], 7, 1) != 0;
    f.buffer = uint8_t(bits(w[0], 8, 8));
    f.source = uint8_t(bits(w[0], 16, 7));
    f.source_relative = bits(w[0], 23, 1) != 0;
    f.source_channel = uint8_t(bits(w[0], 24, 2));
    f.mega_fetch = uint8_t(bits(w[0], 26, 6));
    if (f.op == tex::VTX_SEMANTIC) f.target = uint8_t(bits(w[1], 0, 8));
    else { f.target = uint8_t(bits(w[1], 0, 7)); f.target_relative = bits(w[1], 7, 1) != 0; }
    for (uint32_t c = 0; c < 4; ++c) f.select[c] = uint8_t(bits(w[1], 9 + 3 * c, 3));
    f.format_of_buffer = bits(w[1], 21, 1) != 0;
    f.format = uint8_t(bits(w[1], 22, 6));
    f.number = uint8_t(bits(w[1], 28, 2));
    f.is_signed = bits(w[1], 30, 1) != 0;
    f.no_zero = bits(w[1], 31, 1) != 0;
    f.offset = uint16_t(bits(w[2], 0, 16));
    f.endian = uint8_t(bits(w[2], 16, 2));
    f.no_stride = bits(w[2], 18, 1) != 0;
    f.is_mega = bits(w[2], 19, 1) != 0;
    f.other_constants = bits(w[2], 20, 1) != 0;
    return f;
}

TextureFetch decode_texture_fetch(const uint32_t* w) {
    TextureFetch f;
    f.op = uint8_t(bits(w[0], 0, 5));
    f.border_fraction = bits(w[0], 5, 1) != 0;
    f.whole_quad = bits(w[0], 7, 1) != 0;
    f.resource = uint8_t(bits(w[0], 8, 8));
    f.source = uint8_t(bits(w[0], 16, 7));
    f.source_relative = bits(w[0], 23, 1) != 0;
    f.other_constants = bits(w[0], 24, 1) != 0;
    f.target = uint8_t(bits(w[1], 0, 7));
    f.target_relative = bits(w[1], 7, 1) != 0;
    for (uint32_t c = 0; c < 4; ++c) f.select[c] = uint8_t(bits(w[1], 9 + 3 * c, 3));
    f.bias = int8_t(signed_bits(w[1], 21, 7));
    f.normalized = uint8_t(bits(w[1], 28, 4));
    for (uint32_t c = 0; c < 3; ++c) f.offset[c] = int8_t(signed_bits(w[2], 5 * c, 5));
    f.sampler = uint8_t(bits(w[2], 15, 5));
    for (uint32_t c = 0; c < 4; ++c) f.from[c] = uint8_t(bits(w[2], 20 + 3 * c, 3));
    return f;
}

MemoryRead decode_memory_read(const uint32_t* w) {
    MemoryRead r;
    r.element = uint8_t(bits(w[0], 5, 2));
    r.op = uint8_t(bits(w[0], 8, 3));
    r.indexed = bits(w[0], 12, 1) != 0;
    r.source = uint8_t(bits(w[0], 16, 7));
    r.source_relative = bits(w[0], 23, 1) != 0;
    r.source_channel = uint8_t(bits(w[0], 24, 2));
    r.burst = uint8_t(bits(w[0], 26, 4) + 1);
    r.target = uint8_t(bits(w[1], 0, 7));
    r.target_relative = bits(w[1], 7, 1) != 0;
    for (uint32_t c = 0; c < 4; ++c) r.select[c] = uint8_t(bits(w[1], 9 + 3 * c, 3));
    r.format = uint8_t(bits(w[1], 22, 6));
    r.number = uint8_t(bits(w[1], 28, 2));
    r.is_signed = bits(w[1], 30, 1) != 0;
    r.no_zero = bits(w[1], 31, 1) != 0;
    r.base = uint16_t(bits(w[2], 0, 13));
    r.endian = uint8_t(bits(w[2], 16, 2));
    r.array_size = uint16_t(bits(w[2], 20, 12));
    return r;
}

bool decode_fetches(std::span<const uint32_t> words, uint32_t address, uint32_t count, bool vertex, std::vector<FetchInstruction>& out, std::string* error) {
    const size_t first = size_t(address) * 2, end = first + size_t(count) * 4;
    if (end > words.size()) return say(error, "the %s clause at %u needs %u words more than there are", vertex ? "VTX" : "TEX", address, unsigned(end - words.size()));
    for (uint32_t n = 0; n < count; ++n) {
        const uint32_t* w = words.data() + first + n * 4;
        const uint32_t op = bits(w[0], 0, 5);
        FetchInstruction f;
        f.is_memory = op == tex::MEM;
        f.is_vertex = !f.is_memory && (vertex || op == tex::VTX_FETCH || op == tex::VTX_SEMANTIC);       // a texture clause may read buffers too
        if (f.is_memory) {
            f.memory = decode_memory_read(w);
        } else if (f.is_vertex) {
            f.vertex = decode_vertex_fetch(w);
            if (op > tex::MEM) return say(error, "the VTX clause at %u: there is no vertex fetch instruction 0x%02X", address, op);
        } else {
            f.texture = decode_texture_fetch(w);
        }
        out.push_back(f);
    }
    return true;
}

}  // namespace nue::legacy::wiiu::latte::microcode
