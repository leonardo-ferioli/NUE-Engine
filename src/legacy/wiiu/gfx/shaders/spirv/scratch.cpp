// The scratch buffer: where a compiler puts registers when a program needs more of them than there are. Each pixel or vertex has a part of its own, which nobody else sees and which
// ends with the program: here it is an array of the module. Places and sizes count in vec4s.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

Id Translator::scratch_word(Id vec4, uint32_t channel) {
    Module& m = c_.m;
    if (copying_) stop("the program that copies vertices uses a scratch buffer");
    if (uses_.scratch > kLargestScratch) stop("the program uses %u vec4s of scratch memory", uses_.scratch);
    if (!scratch_) {
        const Id type = m.t_array(c_.t_u, uses_.scratch * 4);
        scratch_ = m.global(Private, type, m.null_of(type));
    }
    const Id word = c_.add_u(c_.op_u(OpShiftLeftLogical, c_.glsl_u(GUMin, {vec4, c_.u(uses_.scratch - 1)}), c_.u(2)), channel);
    return m.pure(OpAccessChain, m.t_ptr(Private, c_.t_u), {scratch_, word});
}
Id Translator::scratch_load(Id vec4, uint32_t channel) {
    const Id v = c_.m.op_id(OpLoad, c_.t_u, {scratch_word(vec4, channel)});
    return c_.select_u(c_.op_b(OpULessThan, vec4, c_.u(uses_.scratch)), v, c_.u(0));
}

// MEM_SCRATCH: registers to the buffer, or back (types 2 and 3, the older of the two ways to read).
void Translator::scratch_export(const Export& e) {
    if (e.element != 3) stop("MEM_SCRATCH with elements of %u words", e.element + 1u);
    const Id moved = e.type & 1 ? read_register(e.index, 0) : 0;
    for (uint32_t n = 0; n < e.burst; ++n) {
        const uint32_t reg = (e.source + n) & 127;
        const Id vec4 = moved ? c_.add_u(moved, e.base + n) : c_.u(e.base + n);
        for (uint32_t k = 0; k < 4; ++k) {
            if (!(e.mask >> k & 1)) continue;
            if (e.type >= 2) { write_maybe(reg, e.source_relative, k, scratch_load(vec4, k)); continue; }
            // Behind the end nothing is written: what the last place holds is stored again.
            const Id place = scratch_word(vec4, k), v = read_maybe(reg, e.source_relative, k), before = c_.m.op_id(OpLoad, c_.t_u, {place});
            c_.m.op(OpStore, {place, c_.select_u(c_.op_b(OpULessThan, vec4, c_.u(uses_.scratch)), v, before)});
        }
    }
}

void Translator::memory_read(const MemoryRead& r) {
    if (r.op != 0) stop("a program reads memory that programs share (MEM_OP %u)", r.op);
    const VertexFormat* format = vertex_format(r.format);
    if (!format || r.element != 3) stop("a read of the scratch buffer with data format %u and elements of %u words", r.format, r.element + 1u);
    const Id moved = r.indexed ? read_maybe(r.source, r.source_relative, r.source_channel) : 0;
    for (uint32_t n = 0; n < r.burst; ++n) {
        const Id vec4 = moved ? c_.add_u(moved, r.base + n) : c_.u(r.base + n);
        Four words{};
        for (uint32_t k = 0; k < (format->bytes + 3u) / 4; ++k) words[k] = scratch_load(vec4, k);
        write_result((r.target + n) & 127, r.target_relative, r.select, unpack(*format, {r.number, r.is_signed, r.no_zero}, swapped(words, r.endian)), false);
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
