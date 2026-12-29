// Vertex fetches inside of a program: uniform blocks read as buffers, with an index that the program computes; and the ring of a geometry program.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

static constexpr uint32_t kRing = 0x9F;                    // the buffer that SQ_VTX_CONSTANT numbers behind the uniform blocks

void Translator::buffer_instruction(const VertexFetch& v) {
    if (v.other_constants) stop("a fetch reads the buffers of another stage (ALT_CONST)");
    if (v.op == tex::MEM) stop("a program reads memory that programs write (MEM)");
    if (v.op == tex::VTX_SEMANTIC) stop("VTX_SEMANTIC outside of a fetch shader");
    if (v.buffer == kRing) { ring_read(v); return; }
    if (v.buffer < kUniformBlockId || v.buffer >= kUniformBlockId + 16) stop("a program fetches from buffer %u by itself, and only uniform blocks are read that way", v.buffer);
    // USE_CONST_FIELDS: the format is what GX2 writes for a uniform block, four words without a change.
    const VertexFormat* format = vertex_format(v.format_of_buffer ? 34 : v.format);
    if (!format) stop("data format %u of a fetch", v.format);
    if (v.offset % 4) stop("a fetch at byte %u of a vec4", v.offset);

    Block& b = block(ConstantUse::UniformBlock, v.buffer - kUniformBlockId, uses_.blocks[v.buffer - kUniformBlockId]);
    const Id index = read_maybe(v.source, v.source_relative, v.source_channel);
    const uint32_t first = v.offset / 4, count = (format->bytes + 3u) / 4;
    Four words{};
    for (uint32_t n = 0; n < count; ++n) {
        const Id vec4 = c_.add_u(index, (first + n) / 4), inside = c_.op_b(OpULessThan, vec4, c_.u(b.vec4s));      // behind the end of a buffer there are zeros
        words[n] = c_.select_u(inside, block_word(b, c_.glsl_u(GUMin, {vec4, c_.u(b.vec4s - 1)}), (first + n) % 4), c_.u(0));
    }
    const Numbers numbers = v.format_of_buffer ? Numbers{1, false, false} : Numbers{v.number, v.is_signed, v.no_zero};
    const Four bits = unpack(*format, numbers, swapped(words, v.format_of_buffer ? 0 : v.endian));
    write_result(v.target, v.target_relative, v.select, bits, false);
}

}  // namespace nue::legacy::wiiu::latte::translation
