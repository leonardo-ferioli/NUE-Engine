// The other way: the vertex layout that a fetch shader stands for, whoever wrote it.
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "shaders/fetch/formats.hpp"
#include "shaders/microcode/program.hpp"

namespace nue::legacy::wiiu::latte {
using namespace microcode;

bool read_fetch_shader(std::span<const uint8_t> code, std::vector<Fetch>& out, std::string* error) {
    out.clear();
    std::vector<uint32_t> words(code.size() / 4);
    for (size_t n = 0; n < words.size(); ++n) words[n] = uint32_t(code[n * 4]) | uint32_t(code[n * 4 + 1]) << 8 | uint32_t(code[n * 4 + 2]) << 16 | uint32_t(code[n * 4 + 3]) << 24;
    Program p;
    if (!decode(words, p, error)) return false;
    for (const Cf& c : p.cf) {
        if (c.kind == CfKind::Alu) return say(error, "CF %u: the fetch shader computes something (tessellation), and only layouts are read", c.index);
        if (c.kind == CfKind::Export) return say(error, "CF %u: a fetch shader has no exports", c.index);
        if (c.kind == CfKind::Flow) {
            if (c.op == cf::RETURN || c.op == cf::NOP) continue;
            return say(error, "CF %u: %s in a fetch shader", c.index, cf_name(c.op));
        }
        for (const FetchInstruction& i : c.fetch) {
            const VertexFetch& v = i.vertex;
            if (!i.is_vertex) return say(error, "CF %u: a fetch shader reads a texture", c.index);
            if (v.op == tex::MEM) return say(error, "CF %u: a fetch shader reads memory", c.index);
            if (v.buffer < kAttributeBufferId || v.buffer >= kAttributeBufferId + 16) return say(error, "CF %u: a fetch shader reads buffer %u, which is no attribute buffer", c.index, v.buffer);
            if (v.source != 0 || v.source_relative || v.target_relative) return say(error, "CF %u: a fetch shader finds its index in R%u", c.index, v.source);
            if (v.format_of_buffer) return say(error, "CF %u: the format of an attribute is in its buffer", c.index);
            if (!vertex_format(v.format)) return say(error, "CF %u: data format %u is none of a vertex", c.index, v.format);
            Fetch f;
            f.semantic = v.target;
            f.to_register = v.op == tex::VTX_FETCH;
            f.buffer = uint8_t(v.buffer - kAttributeBufferId);
            f.offset = v.offset;
            f.format = v.format;
            f.number = v.number;
            f.endian = v.endian;
            f.is_signed = v.is_signed;
            f.no_zero = v.no_zero;
            f.per_instance = v.source_channel != 0;
            f.step = v.source_channel;
            f.select = v.select;
            out.push_back(f);
        }
    }
    return true;
}

}  // namespace nue::legacy::wiiu::latte
