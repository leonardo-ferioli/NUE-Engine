#include "shaders/spirv/scan.hpp"

#include "nue_legacy/wiiu/gfx/shaders.hpp"

#include <algorithm>

namespace nue::legacy::wiiu::latte::translation {
using namespace microcode;

static void scan_register(Uses& u, uint32_t n, uint32_t channel, bool relative) {
    if (relative) { u.indexed = true; u.first = {15, 15}; }
    else if (n < 2) u.first[n] |= uint8_t(1u << (channel & 3));
}

static void scan_block(Uses& u, uint32_t bank, uint32_t vec4s) {
    uint32_t& size = u.blocks[bank];
    size = std::max(size, std::min(vec4s, kLargestBlock));
}

static void scan_alu(Uses& u, const Cf& c) {
    for (const Kcache& k : c.alu.kcache) if (k.mode) scan_block(u, k.bank, k.mode == 3 ? kLargestBlock : k.line * 16u + (k.mode == 1 ? 16 : 32));
    for (const Group& g : c.alu.groups) {
        for (const Alu& i : g.instructions) {
            for (uint32_t n = 0; n < i.info->operands; ++n) {
                const Operand& o = i.source[n];
                if (o.select < source::KCACHE0) scan_register(u, o.select, o.channel, o.relative);
                if (o.select >= source::FILE) u.file = std::max(u.file, o.relative ? 256u : o.select - source::FILE + 1u);
            }
            if (i.write && i.target_relative) u.indexed = true;
        }
    }
}

static void scan_fetch(Uses& u, const FetchInstruction& f) {
    if (f.is_memory) {
        const MemoryRead& r = f.memory;
        if (r.indexed) scan_register(u, r.source, r.source_channel, r.source_relative);
        if (r.target_relative) u.indexed = true;
        if (r.op == 0) u.scratch = std::max(u.scratch, r.base + (r.indexed ? std::max<uint32_t>(r.array_size + 1u, r.burst) : r.burst));
        return;
    }
    if (f.is_vertex) {
        const VertexFetch& v = f.vertex;
        scan_register(u, v.source, v.source_channel, v.source_relative);
        if (v.target_relative) u.indexed = true;
        if (v.buffer >= kUniformBlockId && v.buffer < kUniformBlockId + 16) scan_block(u, v.buffer - kUniformBlockId, kLargestBlock);
        return;
    }
    const TextureFetch& t = f.texture;
    for (const uint8_t s : t.from) if (s < 4) scan_register(u, t.source, s, t.source_relative);
    if (t.target_relative) u.indexed = true;
    if (t.resource >= 32) return;                          // the translation stops at it
    const bool reads = t.op >= tex::FETCH4 || t.op == tex::LD || t.op == tex::GET_TEXTURE_RESINFO || t.op == tex::GET_NUMBER_OF_SAMPLES || t.op == tex::GET_COMP_TEX_LOD;
    if (reads) u.textures |= 1u << t.resource;
    if (t.op >= tex::SAMPLE + 8) u.compared[t.resource] = true;
}

static void scan_export(Uses& u, const Export& e) {
    for (uint32_t n = 0; n < e.burst; ++n) for (uint32_t channel = 0; channel < 4; ++channel) scan_register(u, e.source + n, channel, e.source_relative);
    if (e.op == mem::EXPORT || e.op == mem::EXPORT_DONE) {
        for (uint32_t n = 0; n < e.burst; ++n) {
            if (e.type == 2) u.parameters.insert(e.base + n);
            if (e.type == 0 && e.base + n == 61) u.exports_depth = true;
        }
    } else {
        if (e.type & 1) scan_register(u, e.index, 0, false);
        if (e.op == mem::SCRATCH) u.scratch = std::max(u.scratch, e.base + (e.type & 1 ? std::max<uint32_t>(e.array_size + 1u, e.burst) : e.burst));
    }
}

void scan(const Program& program, Uses& uses) {
    for (const Cf& c : program.cf) {
        if (c.kind == CfKind::Alu) scan_alu(uses, c);
        if (c.kind == CfKind::Fetch) for (const FetchInstruction& f : c.fetch) scan_fetch(uses, f);
        if (c.kind == CfKind::Export) scan_export(uses, c.exports);
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
