// What a vertex program starts with: the number of the vertex and of the instance in R0, and the attributes that the fetch shader puts into the registers from R1 on.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

// Formats of whole numbers: 1, 2, 3 and 4 components (0: there is none with 3) of 8, 16 and 32 bits. DXGI numbers, which d3d11x::Format takes as they are.
static constexpr uint32_t kRaw8[5] = {0, 62, 50, 0, 30}, kRaw16[5] = {0, 57, 36, 0, 12}, kRaw32[5] = {0, 42, 17, 7, 3};

Id Translator::builtin(uint32_t storage, uint32_t which, Id type) {
    const Id variable = c_.m.global(storage, type);
    c_.m.decorate(variable, {DecBuiltIn, which});
    return variable;
}

// The renderer's numbers have the base vertex and the first instance in them, the console's do not.
void Translator::vertex_begin() {
    Module& m = c_.m;
    d3d11x::TranslatedShader& s = out_.shader;
    const uint8_t first = uses_.first[0];
    const auto number = [&](uint32_t which, uint32_t base, uint32_t word) {
        const Id v = c_.i_bits(m.op_id(OpLoad, c_.t_i, {builtin(Input, which, c_.t_i)}));
        if (!options_.draw_parameters) return c_.op_u(OpISub, v, layer(word));
        m.capability(CapDrawParameters);
        m.extension("SPV_KHR_shader_draw_parameters");
        return c_.op_u(OpISub, v, c_.i_bits(m.op_id(OpLoad, c_.t_i, {builtin(Input, base, c_.t_i)})));
    };
    if (first & 1) { vertex_index_ = number(BiVertexIndex, BiBaseVertex, 0); s.uses_vertex_id = true; }
    if (first & 14) { instance_index_ = number(BiInstanceIndex, BiBaseInstance, 1); s.uses_instance_id = true; }
    first_registers();
}

// R0: the vertex, the instance divided by each of the two step rates, the instance.
void Translator::first_registers() {
    const uint8_t first = uses_.first[0];
    if (vertex_index_) write_register(0, 0, vertex_index_);
    for (uint32_t n = 1; n < 4; ++n) {
        if (!(first >> n & 1)) continue;
        const uint32_t rate = n < 3 ? step_rate(n) : 1;
        write_register(0, n, rate == 1 ? instance_index_ : c_.op_u(OpUDiv, instance_index_, c_.u(rate)));
    }
}

// The input layout has whole numbers of 8, 16 or 32 bits, whatever the format is, so that nothing is lost and every byte order works; words are put together again here.
Four Translator::attribute_words(const Fetch& f, const VertexFormat& format) {
    Module& m = c_.m;
    auto& [variable, unit] = attributes_[&f];
    if (!variable) {
        unit = format.element / 8;
        while (f.offset % unit) unit /= 2;                 // cards want elements at multiples of their size
        uint32_t count = format.bytes / unit;
        if (count > 4) stop("the attribute with semantic %u starts at byte %u, which its format does not allow", f.semantic, f.offset);
        if (unit < 4 && count == 3) count = 4;             // there is no such format with three
        const uint32_t location = uint32_t(attributes_.size()) - 1;
        variable = m.global(Input, c_.vec(c_.t_u, count));
        m.decorate(variable, {DecLocation, location});
        const uint32_t number = (unit == 1 ? kRaw8 : unit == 2 ? kRaw16 : kRaw32)[count];
        out_.attributes.push_back({location, d3d11x::Format(number), f.buffer, f.offset, f.per_instance, f.per_instance ? step_rate(f.step) : 0});
        out_.shader.inputs.push_back({"ATTRIBUTE", f.semantic, location, 1, (1u << count) - 1});
    }
    uint32_t count = format.bytes / unit;
    const uint32_t declared = unit < 4 && count == 3 ? 4 : count;
    const Id all = m.pure(OpLoad, c_.vec(c_.t_u, declared), {variable});
    Four words{};
    for (uint32_t n = 0; n < count; ++n) {
        const Id one = declared == 1 ? all : m.extract(c_.t_u, all, n);
        const uint32_t word = n * unit / 4, at = n * unit % 4 * 8;
        words[word] = at ? c_.op_u(OpBitwiseOr, words[word], c_.op_u(OpShiftLeftLogical, one, c_.u(at))) : one;
    }
    return words;
}

// CALL_FS. What the fetch shader says is in the key. An attribute goes to the register whose SQ_VTX_SEMANTIC has its number; the program does not read those without one.
void Translator::fetch_attributes() {
    if (key_.stage != Stage::Vertex && !is_stream()) stop("CALL_FS outside of a vertex program");
    enter_guard();
    for (const Fetch& f : key_.fetch) {
        uint32_t target = f.semantic;
        if (!f.to_register) {
            for (target = 0; target < key_.semantics.size() && (key_.semantics[target] & 0xFF) != f.semantic; ++target) {}
            if (target == key_.semantics.size()) continue;
            ++target;
        }
        const VertexFormat* format = vertex_format(f.format);
        if (!format) stop("data format %u of the attribute with semantic %u", f.format, f.semantic);
        const Four words = is_stream() ? stream_attribute(f, *format) : attribute_words(f, *format);
        const Four bits = unpack(*format, {f.number, f.is_signed, f.no_zero}, swapped(words, f.endian));
        write_result(target & 127, false, f.select, bits, f.number == 1);
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
