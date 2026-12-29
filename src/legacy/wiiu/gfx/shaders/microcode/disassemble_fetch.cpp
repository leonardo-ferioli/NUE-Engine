// Reads of buffers and textures as text.
#include "shaders/microcode/disassemble.hpp"

namespace nue::legacy::wiiu::latte::microcode {

static std::string selection(const std::array<uint8_t, 4>& s) {
    std::string t;
    for (const uint8_t c : s) t += "xyzw01?_"[c & 7];
    return t;
}

static constexpr const char* kNumbers[] = {"NORM", "INT", "SCALED", "?"};
static constexpr const char* kEndian[] = {"NONE", "8IN16", "8IN32", "8IN64"};

std::string text(const VertexFetch& f) {
    static constexpr const char* kTypes[] = {"VERTEX_DATA", "INSTANCE_DATA", "NO_INDEX_OFFSET", "?"};
    std::string t = f.op == tex::VTX_SEMANTIC ? "SEMANTIC " : f.op == tex::VTX_FETCH ? "FETCH " : "? ";
    if (f.op == tex::VTX_SEMANTIC) append(t, "S%u", f.target); else append(t, "R%u%s", f.target, f.target_relative ? "[AL]" : "");
    append(t, ".%s, R%u%s.%c, buffer %u + %u, ", selection(f.select).c_str(), f.source, f.source_relative ? "[AL]" : "", "xyzw"[f.source_channel], f.buffer, f.offset);
    if (f.format_of_buffer) t += "FORMAT_OF_BUFFER";
    else append(t, "FMT(%u) %s %s", f.format, f.is_signed ? "SIGNED" : "UNSIGNED", kNumbers[f.number & 3]);
    append(t, " ENDIAN(%s) %s", kEndian[f.endian & 3], kTypes[f.type & 3]);
    if (f.is_mega) append(t, " MEGA(%u)", f.mega_fetch + 1u);
    if (f.no_zero) t += " NO_ZERO";
    if (f.no_stride) t += " NO_STRIDE";
    if (f.other_constants) t += " ALT_CONST";
    return t;
}

std::string text(const MemoryRead& r) {
    static constexpr const char* kOps[] = {"READ_SCRATCH", "READ_REDUCTION", "READ_SCATTER", "MEM_OP(3)", "LOCAL_DS_WRITE", "LOCAL_DS_READ", "MEM_OP(6)", "MEM_OP(7)"};
    std::string t = kOps[r.op & 7];
    append(t, " R%u", r.target);
    if (r.burst > 1) append(t, "-%u", r.target + r.burst - 1u);
    append(t, "%s.%s, (%u", r.target_relative ? "[AL]" : "", selection(r.select).c_str(), r.base);
    if (r.indexed) append(t, " + R%u%s.%c * %u", r.source, r.source_relative ? "[AL]" : "", "xyzw"[r.source_channel & 3], r.element + 1u);
    append(t, "), FMT(%u) %s %s ENDIAN(%s) ELEM_SIZE(%u) ARRAY_SIZE(%u)", r.format, r.is_signed ? "SIGNED" : "UNSIGNED", kNumbers[r.number & 3], kEndian[r.endian & 3], r.element + 1u,
           r.array_size + 1u);
    return t;
}

std::string text(const TextureFetch& f) {
    std::string t = texture_name(f.op);
    append(t, " R%u%s.%s, R%u%s.%s, t%u, s%u", f.target, f.target_relative ? "[AL]" : "", selection(f.select).c_str(), f.source, f.source_relative ? "[AL]" : "",
           selection(f.from).c_str(), f.resource, f.sampler);
    if (f.bias) append(t, " LOD_BIAS(%g)", double(f.bias) / 16);
    if (f.offset[0] || f.offset[1] || f.offset[2]) append(t, " OFFSET(%g, %g, %g)", f.offset[0] * 0.5, f.offset[1] * 0.5, f.offset[2] * 0.5);
    if (f.normalized != 15) {
        t += " UNNORM(";
        for (uint32_t c = 0; c < 4; ++c) if (!(f.normalized >> c & 1)) t += "xyzw"[c];
        t += ')';
    }
    if (f.whole_quad) t += " WHOLE_QUAD";
    if (f.border_fraction) t += " BORDER_FRACTION";
    if (f.other_constants) t += " ALT_CONST";
    return t;
}

}  // namespace nue::legacy::wiiu::latte::microcode
