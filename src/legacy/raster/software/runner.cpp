#include "runner.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

namespace {

unsigned slot_of(const Operand& o) {
    switch (o.source) {
        case Source::temp: return kTemps + o.index;
        case Source::color0: return kColor0;
        case Source::color1: return kColor1;
        case Source::texcoord: return kTexcoord;
        case Source::extra: return kExtra;
        case Source::position: return kPosition;
        case Source::constant: return kConstants + o.index;
        case Source::target: return kTarget;
        case Source::immediate: break;
    }
    return kImmediates + o.index;
}

unsigned operands(Op op) {
    switch (op) {
        case Op::mov: case Op::floor: case Op::fract: case Op::round: case Op::sqrt: case Op::exp2: case Op::log2: case Op::sample: case Op::sample_level: case Op::fetch: case Op::discard: return 1;
        case Op::mad: case Op::select: return 3;
        default: return 2;
    }
}

float read(const float* file, const In& in, unsigned lane) {
    float v = file[in.at[lane]];
    if (in.absolute) v = std::fabs(v);
    return in.negate ? -v : v;
}

uint32_t shifted_left(uint32_t v, uint32_t by) { return by < 32 ? v << by : 0; }
uint32_t shifted_right(uint32_t v, uint32_t by) { return by < 32 ? v >> by : 0; }

}  // namespace

Decoded::Decoded(const PixelProgram& program) : immediates(program.immediates), writes_depth(program.writes_depth) {
    auto in = [&](const Operand& o) {
        const unsigned slot = slot_of(o);
        if (slot < kConstants) inputs |= uint8_t(1u << slot);
        In made;
        for (unsigned lane = 0; lane < 4; ++lane) made.at[lane] = uint16_t(slot * 4 + o.lanes[lane]);
        made.negate = o.negate;
        made.absolute = o.absolute;
        return made;
    };
    for (const Operation& o : program.operations) {
        Step step;
        step.op = o.op;
        step.sampler = o.sampler;
        step.result = uint16_t((kTemps + (o.op == Op::discard ? 0u : o.result)) * 4);
        const unsigned count = operands(o.op);
        step.a = in(o.a);
        if (count > 1) step.b = in(o.b);
        if (count > 2) step.c = in(o.c);
        if (o.op == Op::sample) sampled |= uint8_t(1u << o.sampler);
        if (o.op == Op::discard) discards = true;
        steps.push_back(step);
    }
    color = in(program.color);
    if (writes_depth) depth = in(program.depth);
    textures = program.samplers();
    constants = program.constants();
}

void Runner::start(const Decoded& program, const DrawDesc& draw, const Surface* const* textures, unsigned pixels) {
    program_ = &program;
    pixels_ = pixels;
    for (unsigned n = 0; n < PixelProgram::kMaxSamplers; ++n) {
        textures_[n] = textures[n];
        samplers_[n] = draw.samplers[n];
    }
    const size_t given = std::min<size_t>(draw.constants.size(), program.constants), kept = std::min<size_t>(program.immediates.size(), 256);
    for (unsigned p = 0; p < pixels; ++p) {
        files_[p].assign(size_t(kSlots) * 4, 0.0f);                 // constants that are not given are 0
        float* file = files_[p].data();
        if (given) std::memcpy(file + kConstants * 4, draw.constants.data(), given * sizeof(Float4));
        if (kept) std::memcpy(file + kImmediates * 4, program.immediates.data(), kept * sizeof(Float4));
    }
}

// Lane by lane: f(a), f(a, b) or f(a, b, c). A result is a temp that nobody has read yet, so it may be written while the operands are read.
template <class F> void Runner::each(const Step& s, F f) {
    for (unsigned p = 0; p < pixels_; ++p) {
        float* file = files_[p].data();
        for (unsigned lane = 0; lane < 4; ++lane) {
            if constexpr (std::is_invocable_v<F, float, float, float>) file[s.result + lane] = f(read(file, s.a, lane), read(file, s.b, lane), read(file, s.c, lane));
            else if constexpr (std::is_invocable_v<F, float, float>) file[s.result + lane] = f(read(file, s.a, lane), read(file, s.b, lane));
            else file[s.result + lane] = f(read(file, s.a, lane));
        }
    }
}

void Runner::dot(const Step& s, unsigned lanes) {
    for (unsigned p = 0; p < pixels_; ++p) {
        float* file = files_[p].data();
        float sum = read(file, s.a, 0) * read(file, s.b, 0);
        for (unsigned lane = 1; lane < lanes; ++lane) sum += read(file, s.a, lane) * read(file, s.b, lane);
        std::fill_n(file + s.result, 4, sum);
    }
}

void Runner::texture(const Step& s) {
    float at[4][4] = {};
    for (unsigned p = 0; p < pixels_; ++p) for (unsigned lane = 0; lane < 4; ++lane) at[p][lane] = read(files_[p].data(), s.a, lane);
    const Surface* t = textures_[s.sampler];
    float lod = -1;
    if (t && s.op == Op::sample && pixels_ == 4) lod = level_of_detail(*t, at[0], at[1], at[2]);
    for (unsigned p = 0; p < pixels_; ++p) {
        Four texel{0, 0, 0, 0};
        if (t && s.op == Op::fetch) texel = fetch(*t, at[p]);
        else if (t) texel = sample(*t, samplers_[s.sampler], at[p][0], at[p][1], s.op == Op::sample_level ? at[p][2] : lod);
        std::copy(texel.begin(), texel.end(), files_[p].begin() + s.result);
    }
}

unsigned Runner::run(unsigned wanted) {
    for (const Step& s : program_->steps) {
        switch (s.op) {
            case Op::mov: each(s, [](float a) { return a; }); break;
            case Op::add: each(s, [](float a, float b) { return a + b; }); break;
            case Op::sub: each(s, [](float a, float b) { return a - b; }); break;
            case Op::mul: each(s, [](float a, float b) { return a * b; }); break;
            case Op::mad: each(s, [](float a, float b, float c) { const float product = a * b; return product + c; }); break;
            case Op::div: each(s, [](float a, float b) { return a / b; }); break;
            case Op::min: each(s, [](float a, float b) { return std::isnan(a) || b < a ? b : a; }); break;         // of NaN and a number: the number
            case Op::max: each(s, [](float a, float b) { return std::isnan(a) || b > a ? b : a; }); break;
            case Op::floor: each(s, [](float a) { return std::floor(a); }); break;
            case Op::fract: each(s, [](float a) { return a - std::floor(a); }); break;
            case Op::round: each(s, [](float a) { return std::nearbyint(a); }); break;
            case Op::sqrt: each(s, [](float a) { return std::sqrt(a); }); break;
            case Op::exp2: each(s, [](float a) { return exp2_float(a); }); break;
            case Op::log2: each(s, [](float a) { return log2_float(a); }); break;
            case Op::dot3: dot(s, 3); break;
            case Op::dot4: dot(s, 4); break;
            case Op::less: each(s, [](float a, float b) { return a < b ? 1.0f : 0.0f; }); break;
            case Op::less_equal: each(s, [](float a, float b) { return a <= b ? 1.0f : 0.0f; }); break;
            case Op::equal: each(s, [](float a, float b) { return a == b ? 1.0f : 0.0f; }); break;
            case Op::not_equal: each(s, [](float a, float b) { return a != b ? 1.0f : 0.0f; }); break;
            case Op::select: each(s, [](float a, float b, float c) { return a != 0 ? b : c; }); break;
            case Op::band: each(s, [](float a, float b) { return float(whole(a) & whole(b)); }); break;
            case Op::bor: each(s, [](float a, float b) { return float(whole(a) | whole(b)); }); break;
            case Op::bxor: each(s, [](float a, float b) { return float(whole(a) ^ whole(b)); }); break;
            case Op::shl: each(s, [](float a, float b) { return float(shifted_left(whole(a), whole(b))); }); break;
            case Op::shr: each(s, [](float a, float b) { return float(shifted_right(whole(a), whole(b))); }); break;
            case Op::sample: case Op::sample_level: case Op::fetch: texture(s); break;
            case Op::discard:
                for (unsigned p = 0; p < pixels_; ++p) if (read(files_[p].data(), s.a, 0) != 0) wanted &= ~(1u << p);
                if (!wanted) return 0;
                break;
            case Op::count: break;
        }
    }
    return wanted;
}

Four Runner::color(unsigned pixel) const {
    const float* file = files_[pixel].data();
    return {read(file, program_->color, 0), read(file, program_->color, 1), read(file, program_->color, 2), read(file, program_->color, 3)};
}
float Runner::depth(unsigned pixel) const { return read(files_[pixel].data(), program_->depth, 0); }

}  // namespace nue::legacy::raster::software
