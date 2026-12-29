// Stream-out: a vertex program as a compute program. One invocation is one vertex; it reads its attributes from the vertex buffers as they are, runs the program, and MEM_STREAM
// writes. What it exports besides is not used.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

static constexpr uint32_t kGroup = 64;

void Translator::stream_begin() {
    Module& m = c_.m;
    m.execution_mode({17, kGroup, 1, 1});                  // LocalSize
    out_.shader.group_size = {kGroup, 1, 1};
    const Id three = c_.vec(c_.t_u, 3);
    stream_place_ = m.extract(c_.t_u, m.op_id(OpLoad, three, {builtin(Input, BiGlobalInvocationId, three)}), 0);
    const Code::If beyond = c_.begin_if(c_.op_b(OpUGreaterThanEqual, stream_place_, layer(8)));      // the last group has more than there is to do
    c_.end_program();
    c_.end_if(beyond);
    vertex_index_ = c_.op_u(OpIAdd, layer(7), stream_place_);
    if (key_.stream.indexed) vertex_index_ = raw_word(raw(BufferUse::Indices, 0), vertex_index_);
    instance_index_ = layer(9);
    first_registers();
}

// A word at any byte: of two neighbours when it does not lie on a word of the buffer.
Id Translator::stream_input_word(Raw& from, Id byte, bool aligned) {
    const Id word = c_.op_u(OpShiftRightLogical, byte, c_.u(2)), low = raw_word(from, word);
    if (aligned) return low;
    const Id high = raw_word(from, c_.add_u(word, 1)), shift = c_.op_u(OpShiftLeftLogical, c_.op_u(OpBitwiseAnd, byte, c_.u(3)), c_.u(3));
    const Id upper = c_.op_u(OpShiftLeftLogical, c_.op_u(OpShiftLeftLogical, high, c_.u(1)), c_.op_u(OpISub, c_.u(31), shift));      // 0 when shift is 0
    return c_.op_u(OpBitwiseOr, c_.op_u(OpShiftRightLogical, low, shift), upper);
}

Four Translator::stream_attribute(const Fetch& f, const VertexFormat& format) {
    if (f.buffer >= key_.stream.attribute_strides.size()) stop("the attribute with semantic %u is in buffer %u", f.semantic, f.buffer);
    const uint32_t stride = key_.stream.attribute_strides[f.buffer], rate = step_rate(f.step);
    const Id index = !f.per_instance ? c_.op_u(OpIAdd, vertex_index_, layer(0))
                                     : c_.op_u(OpIAdd, rate == 1 ? instance_index_ : c_.op_u(OpUDiv, instance_index_, c_.u(rate)), layer(1));
    const Id start = c_.add_u(c_.op_u(OpIMul, index, c_.u(stride)), f.offset);
    Raw& from = raw(BufferUse::Attributes, f.buffer);
    Four words{};
    for (uint32_t n = 0; n < (format.bytes + 3u) / 4; ++n) words[n] = stream_input_word(from, c_.add_u(start, n * 4), stride % 4 == 0 && f.offset % 4 == 0);
    return words;
}

void Translator::stream_write(const Export& e) {
    if (is_geometry()) stop("stream-out behind a geometry program");
    if (!is_stream()) return;                              // drawing: the renderer runs the same program as a compute program for this
    const uint32_t buffer = e.op - mem::STREAM0;
    if (!(key_.stream.buffers >> buffer & 1)) return;
    if (e.type > 1) stop("a program reads a stream-out buffer");
    Module& m = c_.m;
    Id start = c_.op_u(OpIAdd, layer(12 + buffer), c_.op_u(OpIMul, stream_place_, c_.u(key_.stream.strides[buffer])));
    if (e.type == 1) start = c_.op_u(OpIAdd, start, c_.op_u(OpIMul, read_register(e.index, 0), c_.u(e.element + 1u)));
    Raw& to = raw(BufferUse::Stream, buffer);
    for (uint32_t n = 0; n < e.burst; ++n) {
        for (uint32_t k = 0; k < 4; ++k) {
            if (!(e.mask >> k & 1)) continue;
            const Id word = c_.add_u(start, e.base + n * (e.element + 1u) + k);
            m.op(OpStore, {m.pure(OpAccessChain, m.t_ptr(Uniform, c_.t_u), {to.variable, c_.u(0), word}), read_maybe((e.source + n) & 127, e.source_relative, k)});
        }
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
