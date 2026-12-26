#include "nue_legacy/raster/program.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::raster {

namespace {
struct Shape { uint8_t operands; bool result; bool texture; };
constexpr Shape kShapes[] = {
    {1, true, false}, {2, true, false}, {2, true, false}, {2, true, false}, {3, true, false}, {2, true, false}, {2, true, false}, {2, true, false},      // mov .. max
    {1, true, false}, {1, true, false}, {1, true, false}, {1, true, false}, {1, true, false}, {1, true, false},                                          // floor .. log2
    {2, true, false}, {2, true, false},                                                                                                                    // dot3, dot4
    {2, true, false}, {2, true, false}, {2, true, false}, {2, true, false}, {3, true, false},                                                            // less .. select
    {2, true, false}, {2, true, false}, {2, true, false}, {2, true, false}, {2, true, false},                                                            // band .. shr
    {1, true, true}, {1, true, true}, {1, true, true}, {1, false, false},                                                                                  // sample, sample_level, fetch, discard
};
static_assert(sizeof kShapes / sizeof kShapes[0] == size_t(Op::count));

const Operand& operand(const Operation& o, unsigned n) { return n == 0 ? o.a : n == 1 ? o.b : o.c; }

template <class F> void each_operand(const PixelProgram& p, F&& f) {
    for (const Operation& o : p.operations) for (unsigned n = 0; n < kShapes[unsigned(o.op)].operands; ++n) f(operand(o, n));
    f(p.color);
    if (p.writes_depth) f(p.depth);
}

class Hash {
public:
    uint64_t value = 0xCBF29CE484222325ull;
    void byte(uint8_t b) { value = (value ^ b) * 0x100000001B3ull; }
    void word(uint32_t v) { for (int i = 0; i < 4; ++i) byte(uint8_t(v >> (8 * i))); }
    void real(float f) { uint32_t v; std::memcpy(&v, &f, 4); word(v); }
    void operand(const Operand& o) {
        byte(uint8_t(o.source));
        byte(o.index);
        for (uint8_t lane : o.lanes) byte(lane);
        byte(uint8_t(uint8_t(o.negate) | uint8_t(o.absolute) << 1));
    }
};
}  // namespace

bool PixelProgram::reads_target() const {
    bool found = false;
    each_operand(*this, [&](const Operand& o) { found |= o.source == Source::target; });
    return found;
}

uint8_t PixelProgram::samplers() const {
    uint8_t mask = 0;
    for (const Operation& o : operations) if (kShapes[unsigned(o.op)].texture) mask |= uint8_t(1u << o.sampler);
    return mask;
}

unsigned PixelProgram::constants() const {
    unsigned count = 0;
    each_operand(*this, [&](const Operand& o) { if (o.source == Source::constant) count = std::max(count, o.index + 1u); });
    return count;
}

uint64_t PixelProgram::hash() const {
    Hash h;
    h.word(uint32_t(operations.size()));
    for (const Operation& o : operations) {
        const Shape& shape = kShapes[unsigned(o.op)];
        h.byte(uint8_t(o.op));
        h.byte(shape.result ? o.result : 0);
        h.byte(shape.texture ? o.sampler : 0);
        for (unsigned n = 0; n < shape.operands; ++n) h.operand(operand(o, n));
    }
    h.word(uint32_t(immediates.size()));
    for (const Float4& v : immediates) { h.real(v.x); h.real(v.y); h.real(v.z); h.real(v.w); }
    h.operand(color);
    h.byte(writes_depth);
    if (writes_depth) h.operand(depth);
    return h.value;
}

std::string PixelProgram::check() const {
    bool written[kMaxTemps] = {};
    std::string found;
    auto look = [&](const Operand& o, const std::string& where) {
        if (!found.empty()) return;
        for (uint8_t lane : o.lanes) if (lane > 3) found = where + ": a lane above 3";
        if (o.source == Source::temp && (o.index >= kMaxTemps || !written[o.index])) found = where + ": reads temp " + std::to_string(o.index) + " before it is written";
        if (o.source == Source::constant && o.index >= kMaxConstants) found = where + ": constant " + std::to_string(o.index) + " of " + std::to_string(kMaxConstants);
        if (o.source == Source::immediate && o.index >= immediates.size()) found = where + ": an immediate that is not there";
    };
    for (size_t i = 0; i < operations.size() && found.empty(); ++i) {
        const Operation& o = operations[i];
        const std::string where = "operation " + std::to_string(i);
        if (o.op >= Op::count) return where + ": unknown";
        const Shape& shape = kShapes[unsigned(o.op)];
        for (unsigned n = 0; n < shape.operands; ++n) look(operand(o, n), where);
        if (shape.texture && o.sampler >= kMaxSamplers) return where + ": texture " + std::to_string(o.sampler) + " of " + std::to_string(kMaxSamplers);
        if (!shape.result) continue;
        if (o.result >= kMaxTemps) return where + ": more than " + std::to_string(kMaxTemps) + " temps";
        if (written[o.result]) return where + ": writes temp " + std::to_string(o.result) + " again";
        written[o.result] = true;
    }
    look(color, "the colour");
    if (writes_depth) look(depth, "the depth");
    return found;
}

ProgramBuilder::Value ProgramBuilder::value(float x, float y, float z, float w) {
    Value v;
    v.source = Source::immediate;
    const Float4 f{x, y, z, w};
    std::vector<Float4>& all = program_.immediates;
    size_t at = 0;
    while (at < all.size() && !(all[at] == f)) ++at;
    if (at == all.size()) all.push_back(f);
    v.index = uint8_t(at);
    return v;
}

ProgramBuilder::Value ProgramBuilder::swizzle(Value v, unsigned x, unsigned y, unsigned z, unsigned w) {
    const uint8_t old[4] = {v.lanes[0], v.lanes[1], v.lanes[2], v.lanes[3]};
    v.lanes[0] = old[x & 3];
    v.lanes[1] = old[y & 3];
    v.lanes[2] = old[z & 3];
    v.lanes[3] = old[w & 3];
    return v;
}

}  // namespace nue::legacy::raster
