// Pixel programs: what a fixed-function chip does to one pixel, as a short list of operations on groups of four floats. The layer of a console builds one from the state that matters (combiner, texture
// function, fog, tests), keeps it by a key of that state, and gives it to the device once. A device translates it (bgfx: to SPIR-V) or runs it (software).
//
//   ProgramBuilder b;
//   auto texel = b.sample(0, b.texcoord());
//   auto color = b.mul(texel, b.color0());
//   b.discard(b.less(b.alpha(color), b.constant(0)));       // constant(0) is DrawDesc::constants[0]
//   b.output(color);
//   Program p = device.create_program(b.finish("modulate"));
//
// Every value has four lanes. A comparison gives 1 or 0 in each lane. The bit operations (band, shl, ...) take lanes that hold whole numbers from 0 to 2^24.
#pragma once

#include "nue_legacy/raster/types.hpp"

#include <string>
#include <vector>

namespace nue::legacy::raster {

enum class Op : uint8_t {
    mov, add, sub, mul, mad, div, min, max, floor, fract, round, sqrt, exp2, log2,        // mad: a * b + c. round: to even
    dot3, dot4,                                                                          // the result in all four lanes
    less, less_equal, equal, not_equal,                                                  // of a and b
    select,                                                                              // a != 0 ? b : c, lane by lane
    band, bor, bxor, shl, shr,                                                           // whole numbers
    sample,                                                                              // texture `sampler` at a.xy (0 to 1), with its sampler
    sample_level,                                                                        // the same at mip level a.z
    fetch,                                                                               // the texel at whole coordinates a.xy of level a.z, no sampler; outside the texture: 0
    discard,                                                                             // the pixel is not drawn when a.x != 0
    count
};

enum class Source : uint8_t {
    temp,          // the result of an earlier operation
    color0, color1,          // of the vertices, 0 to 1
    texcoord,                // s, t, q, fog
    extra,                   // s1, t1, u, v
    position,                // x, y in pixels of the target (centre of the pixel, y grows downwards), depth 0 to 1, 1 / w
    constant,                // DrawDesc::constants
    immediate,               // PixelProgram::immediates
    target                   // the colour that is in the target now. Only with Caps::read_target, and not for pixels that overlap in one draw
};

struct Operand {
    Source source = Source::immediate;
    uint8_t index = 0;
    uint8_t lanes[4] = {0, 1, 2, 3};       // which lane of the source each lane reads
    bool negate = false, absolute = false;  // absolute first
    friend bool operator==(const Operand&, const Operand&) = default;
};

struct Operation {
    Op op = Op::mov;
    uint8_t result = 0;                    // temp
    uint8_t sampler = 0;
    Operand a, b, c;
    friend bool operator==(const Operation&, const Operation&) = default;
};

struct PixelProgram {
    static constexpr unsigned kMaxTemps = 96, kMaxConstants = 64, kMaxSamplers = 8;
    std::string name;                      // for messages; not part of what it is
    std::vector<Operation> operations;
    std::vector<Float4> immediates;
    Operand color;                         // the pixel's colour, R G B A, cut to 0..1 when it is written
    Operand depth;                         // lane x, when writes_depth
    bool writes_depth = false;

    bool reads_target() const;
    uint8_t samplers() const;              // bit n: texture n is read
    unsigned constants() const;            // how many constants it reads (the highest index + 1)
    uint64_t hash() const;                 // of everything but the name; the same on every host
    // "" when it is well formed: temps written before they are read, indices in range. Every device calls it first.
    std::string check() const;
};

class ProgramBuilder {
public:
    using Value = Operand;

    Value color0() const { return input(Source::color0); }
    Value color1() const { return input(Source::color1); }
    Value texcoord() const { return input(Source::texcoord); }
    Value extra() const { return input(Source::extra); }
    Value position() const { return input(Source::position); }
    Value target() const { return input(Source::target); }
    Value constant(unsigned n) const { return input(Source::constant, n); }
    Value value(float x, float y, float z, float w);           // an immediate
    Value value(float all) { return value(all, all, all, all); }

    // Lanes. swizzle(v, 0, 0, 0, 3) = v.xxxw
    static Value swizzle(Value v, unsigned x, unsigned y, unsigned z, unsigned w);
    static Value red(Value v) { return swizzle(v, 0, 0, 0, 0); }
    static Value green(Value v) { return swizzle(v, 1, 1, 1, 1); }
    static Value blue(Value v) { return swizzle(v, 2, 2, 2, 2); }
    static Value alpha(Value v) { return swizzle(v, 3, 3, 3, 3); }
    static Value neg(Value v) { v.negate = !v.negate; return v; }
    static Value abs(Value v) { v.negate = false; v.absolute = true; return v; }

    Value mov(Value a) { return put(Op::mov, a); }
    Value add(Value a, Value b) { return put(Op::add, a, b); }
    Value sub(Value a, Value b) { return put(Op::sub, a, b); }
    Value mul(Value a, Value b) { return put(Op::mul, a, b); }
    Value mad(Value a, Value b, Value c) { return put(Op::mad, a, b, c); }
    Value div(Value a, Value b) { return put(Op::div, a, b); }
    Value min(Value a, Value b) { return put(Op::min, a, b); }
    Value max(Value a, Value b) { return put(Op::max, a, b); }
    Value clamp01(Value a) { return min(max(a, value(0)), value(1)); }
    Value lerp(Value a, Value b, Value amount) { return mad(sub(b, a), amount, a); }             // a + (b - a) * amount
    Value floor(Value a) { return put(Op::floor, a); }
    Value fract(Value a) { return put(Op::fract, a); }
    Value round(Value a) { return put(Op::round, a); }
    Value sqrt(Value a) { return put(Op::sqrt, a); }
    Value exp2(Value a) { return put(Op::exp2, a); }
    Value log2(Value a) { return put(Op::log2, a); }
    Value dot3(Value a, Value b) { return put(Op::dot3, a, b); }
    Value dot4(Value a, Value b) { return put(Op::dot4, a, b); }
    Value less(Value a, Value b) { return put(Op::less, a, b); }
    Value less_equal(Value a, Value b) { return put(Op::less_equal, a, b); }
    Value greater(Value a, Value b) { return put(Op::less, b, a); }
    Value greater_equal(Value a, Value b) { return put(Op::less_equal, b, a); }
    Value equal(Value a, Value b) { return put(Op::equal, a, b); }
    Value not_equal(Value a, Value b) { return put(Op::not_equal, a, b); }
    Value select(Value condition, Value yes, Value no) { return put(Op::select, condition, yes, no); }
    Value band(Value a, Value b) { return put(Op::band, a, b); }
    Value bor(Value a, Value b) { return put(Op::bor, a, b); }
    Value bxor(Value a, Value b) { return put(Op::bxor, a, b); }
    Value shl(Value a, Value b) { return put(Op::shl, a, b); }
    Value shr(Value a, Value b) { return put(Op::shr, a, b); }
    Value sample(unsigned texture, Value at) { return put(Op::sample, at, {}, {}, texture); }
    Value sample_level(unsigned texture, Value at) { return put(Op::sample_level, at, {}, {}, texture); }
    Value fetch(unsigned texture, Value at) { return put(Op::fetch, at, {}, {}, texture); }
    void discard(Value condition) { Operation o; o.op = Op::discard; o.a = condition; program_.operations.push_back(o); }

    // Colour from one value and alpha from another.
    Value join(Value rgb, Value a) { return select(value(1, 1, 1, 0), rgb, a); }

    void output(Value color) { program_.color = color; }
    void output_depth(Value depth) { program_.depth = depth; program_.writes_depth = true; }
    PixelProgram finish(std::string name) { program_.name = std::move(name); return std::move(program_); }

private:
    static Value input(Source source, unsigned index = 0) { Value v; v.source = source; v.index = uint8_t(index); return v; }
    Value put(Op op, Value a, Value b = {}, Value c = {}, unsigned sampler = 0) {
        Operation o;
        o.op = op;
        o.result = uint8_t(temps_++);
        o.sampler = uint8_t(sampler);
        o.a = a;
        o.b = b;
        o.c = c;
        program_.operations.push_back(o);
        Value v;
        v.source = Source::temp;
        v.index = o.result;
        return v;
    }
    PixelProgram program_;
    unsigned temps_ = 0;
};

}  // namespace nue::legacy::raster
