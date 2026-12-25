// The DXBC container and its signature chunks.
#include "dxbc/tokens.hpp"
#include <cstring>

namespace nue::d3d11x::dxbc {
namespace {

constexpr uint32_t fourcc(const char (&s)[5]) { return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 | uint32_t(uint8_t(s[3])) << 24; }

struct Bytes {
    std::span<const std::byte> b;
    bool has(size_t at, size_t n) const { return at <= b.size() && n <= b.size() - at; }
    uint32_t u32(size_t at) const { uint32_t v = 0; if (has(at, 4)) std::memcpy(&v, b.data() + at, 4); return v; }
    std::string text(size_t at) const { std::string s; while (at < b.size() && b[at] != std::byte{0} && s.size() < 256) s.push_back(char(b[at++])); return s; }
};

// ISGN/OSGN: 24 bytes an element. OSG5: a stream number first. ISG1/OSG1: stream first, minimum precision last.
bool read_signature(Bytes c, size_t element, bool has_stream, std::vector<SignatureElement>& out) {
    if (!c.has(0, 8)) return false;
    const uint32_t count = c.u32(0);
    if (count > 256 || !c.has(8, size_t(count) * element)) return false;
    out.clear();
    for (uint32_t i = 0; i < count; ++i) {
        size_t at = 8 + size_t(i) * element;
        SignatureElement e;
        if (has_stream) { e.stream = c.u32(at); at += 4; }
        e.semantic = c.text(c.u32(at));
        e.semantic_index = c.u32(at + 4); e.system_value = c.u32(at + 8); e.component_type = c.u32(at + 12); e.reg = c.u32(at + 16);
        const uint32_t masks = c.u32(at + 20);
        e.mask = uint8_t(masks & 15); e.used_mask = uint8_t(masks >> 8 & 15);
        out.push_back(std::move(e));
    }
    return true;
}

}  // namespace

size_t container_size(std::span<const std::byte> bytes) {
    const Bytes b{bytes};
    if (!b.has(0, 32) || b.u32(0) != fourcc("DXBC")) return 0;
    const uint32_t size = b.u32(24);
    return size >= 32 && size <= bytes.size() ? size : 0;
}

ParseResult parse(std::span<const std::byte> bytes, Shader& out) {
    out = {};
    const size_t size = container_size(bytes);
    if (!size) return {false, "not a DXBC container, or a truncated one"};
    const Bytes b{bytes.first(size)};
    const uint32_t chunks = b.u32(28);
    if (chunks > 64 || !b.has(32, size_t(chunks) * 4)) return {false, "bad chunk table"};
    bool have_code = false;
    for (uint32_t i = 0; i < chunks; ++i) {
        const uint32_t at = b.u32(32 + size_t(i) * 4);
        if (!b.has(at, 8) || !b.has(size_t(at) + 8, b.u32(size_t(at) + 4))) return {false, "chunk outside the container"};
        const uint32_t tag = b.u32(at);
        const Bytes c{b.b.subspan(size_t(at) + 8, b.u32(size_t(at) + 4))};
        bool ok = true;
        if (tag == fourcc("ISGN")) ok = read_signature(c, 24, false, out.inputs);
        else if (tag == fourcc("ISG1")) ok = read_signature(c, 32, true, out.inputs);
        else if (tag == fourcc("OSGN")) ok = read_signature(c, 24, false, out.outputs);
        else if (tag == fourcc("OSG5")) ok = read_signature(c, 28, true, out.outputs);
        else if (tag == fourcc("OSG1")) ok = read_signature(c, 32, true, out.outputs);
        else if (tag == fourcc("SHDR") || tag == fourcc("SHEX")) {
            std::vector<uint32_t> words(c.b.size() / 4);
            if (!words.empty()) std::memcpy(words.data(), c.b.data(), words.size() * 4);
            const ParseResult r = read_tokens(words, out);
            if (!r.ok) return r;
            have_code = true;
        }
        if (!ok) return {false, "bad signature chunk"};
    }
    if (!have_code) return {false, "no shader code in the container"};
    return {true, {}};
}

}  // namespace nue::d3d11x::dxbc
