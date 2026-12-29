// Reads of buffers and textures as text.
#include "shaders/microcode/disassemble.hpp"

namespace nue::legacy::wiiu::latte::microcode {

static std::string selection(const std::array<uint8_t, 4>& s) {
    std::string t;
    for (const uint8_t c : s) t += "xyzw01?_"[c & 7];
    return t;
}

std::string text(const VertexFetch& f) {
    static constexpr const char* kTypes[] = {"VERTEX_DATA", "INSTANCE_DATA", "NO_INDEX_OFFSET", "?"};
    static constexpr const char* kNumbers[] = {"NORM", "INT", "SCALED", "?"};
    static constexpr const char* kEndian[] = {"NONE", "8IN16", "8IN32", "8IN64"};
    std::string t = f.op == tex::VTX_SEMANTIC ? "SEMANTIC " : f.op == tex::VTX_FETCH ? "FETCH " : "MEM ";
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
