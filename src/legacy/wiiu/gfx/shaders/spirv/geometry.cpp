// Geometry programs. On the console three programs run: the vertex program writes an item for each vertex into a ring, the geometry program reads the items of a triangle and writes
// its vertices into a second ring, and a copy program takes each of them from there to the exports. Here the first ring is the interface between two stages, the second one an array
// of the geometry stage, and the copy program is written out where a vertex is emitted.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

// Geometry shaders: OpExecutionMode
enum : uint32_t { kInvocations = 0, kInputPoints = 19, kInputLines = 20, kInputLinesAdjacency = 21, kTriangles = 22, kInputTrianglesAdjacency = 23, kOutputVertices = 26,
                  kOutputPoints = 27, kOutputLineStrip = 28, kOutputTriangleStrip = 29 };

uint32_t Translator::input_vertices() const {
    switch (key_.primitive) {
        case 1: return 1;
        case 2: case 3: case 18: return 2;
        case 4: case 5: case 6: return 3;
        case 10: case 11: return 4;
        case 12: case 13: return 6;
        default: stop("a geometry program with primitive mode %u", key_.primitive);
    }
}

void Translator::ring_write(const Export& e) {
    if (e.type > 1) stop("a program reads the ring that it writes");
    if (feeds_geometry()) {
        if (e.type == 1 || e.base % 4) stop("a vertex program writes a place of its ring item that is found at run time");
        for (uint32_t n = 0; n < e.burst; ++n) {
            const uint32_t vec4 = e.base / 4u + n;
            if (vec4 * 4 >= key_.rings.vertex_item) stop("a vertex program writes behind the end of its ring item (SQ_ESGS_RING_ITEMSIZE is %u words)", key_.rings.vertex_item);
            for (uint32_t k = 0; k < 4; ++k) if (e.mask >> k & 1) c_.store(ring_out_[vec4][k], read_maybe((e.source + n) & 127, e.source_relative, k));
        }
        return;
    }
    if (!is_geometry() || copying_) stop("MEM_RING in a program that has no ring");
    // The index counts all vertices of the run; the place inside of one of them is what is left of it.
    Module& m = c_.m;
    const uint32_t size = key_.rings.geometry_vertex;
    const Id moved = e.type == 1 ? c_.op_u(OpIMul, read_register(e.index, 0), c_.u(e.element + 1u)) : 0;
    for (uint32_t n = 0; n < e.burst; ++n) {
        for (uint32_t k = 0; k < 4; ++k) {
            if (!(e.mask >> k & 1)) continue;
            const uint32_t fixed = e.base + n * (e.element + 1u) + k;
            const Id word = moved ? c_.op_u(OpUMod, c_.add_u(moved, fixed), c_.u(size)) : c_.u(fixed % size);
            m.op(OpStore, {m.pure(OpAccessChain, m.t_ptr(Private, c_.t_u), {ring_item_, word}), read_maybe((e.source + n) & 127, e.source_relative, k)});
        }
    }
}

void Translator::vertex_ring_end() {
    Module& m = c_.m;
    for (uint32_t n = 0; n < ring_out_.size(); ++n) {
        const Id type = c_.vec(c_.t_u, 4), variable = m.global(Output, type);
        m.decorate(variable, {DecLocation, n});
        Module::Words parts;
        for (Cell& cell : ring_out_[n]) parts.push_back(c_.load(cell));
        m.op(OpStore, {variable, m.construct(type, parts)});
    }
    c_.end_program();
}

void Translator::geometry_begin() {
    Module& m = c_.m;
    const Rings& r = key_.rings;
    if (!r.vertex_item || !r.geometry_vertex || r.geometry_item < r.geometry_vertex) stop("the key does not say how large the ring items of the geometry program are");
    const uint32_t vertices = input_vertices(), most = r.geometry_item / r.geometry_vertex;
    m.capability(CapGeometry);
    m.execution_mode({kInvocations, 1});
    m.execution_mode({vertices == 1 ? kInputPoints : vertices == 2 ? kInputLines : vertices == 3 ? kTriangles : vertices == 4 ? kInputLinesAdjacency : kInputTrianglesAdjacency});
    m.execution_mode({r.output == 0 ? kOutputPoints : r.output == 1 ? kOutputLineStrip : kOutputTriangleStrip});
    m.execution_mode({kOutputVertices, most});
    for (uint32_t n = 0; n < (r.vertex_item + 3) / 4; ++n) {
        ring_inputs_.push_back(m.global(Input, m.t_array(c_.vec(c_.t_u, 4), vertices)));
        m.decorate(ring_inputs_.back(), {DecLocation, n});
    }
    const Id item = m.t_array(c_.t_u, r.geometry_vertex);
    ring_item_ = m.global(Private, item, m.null_of(item));
    prepare_vertex_outputs();
    // Where the vertices are: R0.x, y, w and, with neighbours, R1.x, y, z. Here they are their numbers. R0.z is the number of the triangle.
    write_register(0, 0, c_.u(0));
    write_register(0, 1, c_.u(1));
    write_register(0, 3, c_.u(2));
    for (uint32_t n = 3; n < vertices; ++n) write_register(1, n - 3, c_.u(n));
    if (uses_.first[0] & 4) {
        const Id number = builtin(Input, BiPrimitiveId, c_.t_i);
        write_register(0, 2, c_.i_bits(m.op_id(OpLoad, c_.t_i, {number})));
    }
}

void Translator::ring_read(const VertexFetch& v) {
    if (!is_geometry()) stop("a program reads a ring that it does not have");
    const VertexFormat* format = vertex_format(v.format_of_buffer ? 34 : v.format);
    if (!format || v.offset % 4) stop("a fetch from the ring with data format %u at byte %u", v.format, v.offset);
    Module& m = c_.m;
    const uint32_t vertices = input_vertices(), first = v.offset / 4u, count = (format->bytes + 3u) / 4;
    const Id vertex = copying_ ? 0 : c_.glsl_u(GUMin, {read_maybe(v.source, v.source_relative, v.source_channel), c_.u(vertices - 1)});
    Four words{};
    for (uint32_t n = 0; n < count; ++n) {
        const uint32_t word = first + n;
        if (word >= (copying_ ? key_.rings.geometry_vertex : key_.rings.vertex_item)) stop("a fetch from behind the end of a ring item");
        words[n] = copying_ ? m.op_id(OpLoad, c_.t_u, {m.pure(OpAccessChain, m.t_ptr(Private, c_.t_u), {ring_item_, c_.u(word)})})
                            : m.op_id(OpLoad, c_.t_u, {m.pure(OpAccessChain, m.t_ptr(Input, c_.t_u), {ring_inputs_[word / 4], vertex, c_.u(word % 4)})});
    }
    const Numbers numbers = v.format_of_buffer ? Numbers{1, false, false} : Numbers{v.number, v.is_signed, v.no_zero};
    write_result(v.target, v.target_relative, v.select, unpack(*format, numbers, words), false);      // both rings are written and read by the same processor: no byte order
}

// The copy program has registers of its own. It runs for whoever emits: inside of the clause that is being written, as if it were a subroutine.
void Translator::run_copy() {
    const Program* before = running_;
    const bool certain = certain_, guarded = guarded_;
    const Code::If guard = guard_;
    const size_t depth = depth_, loops = loops_.size();
    std::swap(registers_, copy_registers_);
    frames_.push_back({depth, loops, 0xFFFFFFFF, regions_});
    running_ = &copy_;
    copying_ = true;
    certain_ = true;
    guarded_ = false;
    run_range(0, copy_.cf.size());
    leave_guard();
    if (depth_ != depth) stop("the program that copies vertices leaves something on the stack");
    finished_ = returned_ = false;
    guard_ = guard;
    guarded_ = guarded;
    certain_ = certain;
    copying_ = false;
    running_ = before;
    frames_.pop_back();
    std::swap(registers_, copy_registers_);
}

void Translator::emit(bool vertex, bool cut) {
    if (!is_geometry() || copying_) stop("EMIT_VERTEX outside of a geometry program");
    if (vertex) {
        run_copy();
        write_position();
        write_parameters();
        c_.m.op(OpEmitVertex, {});
    }
    if (cut) c_.m.op(OpEndPrimitive, {});
}

}  // namespace nue::legacy::wiiu::latte::translation
