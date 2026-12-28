// Textures: the machine works out what is asked for, the caller's functions answer.
#include "run/machine.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nue::legacy::spirv::detail {
namespace {

uint32_t to_integer(float v, bool is_signed) {                // what a function that returns floats says about a texture of integers
    if (std::isnan(v)) return 0;
    if (is_signed) return uint32_t(v >= 2147483648.0f ? std::numeric_limits<int32_t>::max() : v <= -2147483648.0f ? std::numeric_limits<int32_t>::min() : int32_t(v));
    return v >= 4294967296.0f ? 0xffffffffu : v > 0 ? uint32_t(v) : 0;
}

}  // namespace

// `image` and `sampler`: the two words of each.
SampleRequest Machine::request(const uint32_t* image, const uint32_t* sampler, const Type& type) const {
    SampleRequest r;
    r.texture = p_.variables[image[0]].binding;
    r.texture_index = image[1];
    r.sampler = p_.variables[sampler[0]].binding;
    r.sampler_index = sampler[1];
    r.dimension = type.dim;
    r.arrayed = type.arrayed;
    return r;
}

// The mask is operand n; what its bits bring follows, from the lowest bit up.
const uint32_t* Machine::image_operands(const Instruction& in, uint32_t n, const Type& type, SampleRequest& r) const {
    if (in.args.size() < n) return nullptr;
    const uint32_t mask = in.args[n - 1], axes = image_coordinates(type);
    uint32_t at = n + 1;
    const auto floats = [&](Vec4& to) { const uint32_t* v = arg(in, at++); for (uint32_t i = 0; i < axes; ++i) to[i] = as_float(v[i]); };
    const auto offset = [&] { const uint32_t* v = arg(in, at++); for (uint32_t i = 0; i < std::min(axes, 3u); ++i) r.offset[i] = int32_t(v[i]); };
    if (mask & IoBias) r.bias = as_float(*arg(in, at++));
    if (mask & IoLod) {
        const uint32_t v = *arg(in, at);
        r.lod = p_.type_of(in.args[at - 1]).kind == Kind::Float ? as_float(v) : float(int32_t(v));
        r.has_lod = true;
        ++at;
    }
    if (mask & IoGrad) { floats(r.dx); floats(r.dy); r.has_gradient = true; }
    if (mask & IoConstOffset) offset();
    if (mask & IoOffset) offset();
    const uint32_t* four = mask & IoConstOffsets ? arg(in, at++) : nullptr;
    if (mask & IoSample) r.sample = *arg(in, at++);
    if (mask & IoMinLod) fail(in, "MinLod is not known to the evaluator");
    return four;
}

Bits4 Machine::texel(const Type& type, const SampleRequest& r) const {
    const Type& number = p_.type(type.element);
    if (number.kind == Kind::Int && io_.sample_integers) return io_.sample_integers(r);
    const Vec4 given = io_.sample ? io_.sample(r) : Vec4{};
    Bits4 bits{};
    for (size_t i = 0; i < 4; ++i) bits[i] = number.kind == Kind::Int ? to_integer(given[i], number.is_signed) : as_bits(given[i]);
    return bits;
}

void Machine::put_texel(const Instruction& in, const Type& type, const SampleRequest& r) {
    const Bits4 bits = texel(type, r);
    std::copy_n(bits.begin(), width(in.type), out(in));
}

void Machine::sample(const Instruction& in) {
    const uint32_t* image = arg(in, 1);
    const Type& type = p_.type(p_.type_of(in.args[0]).element);
    SampleRequest r = request(image, image + 2, type);
    const uint32_t* at = arg(in, 2);
    const uint32_t axes = image_coordinates(type);
    const bool projected = in.op >= OpImageSampleProjImplicitLod, compares = ((in.op - OpImageSampleImplicitLod) & 2) != 0, implicit = ((in.op - OpImageSampleImplicitLod) & 1) == 0;
    for (uint32_t i = 0; i < axes + (type.arrayed ? 1 : 0); ++i) r.at[i] = as_float(at[i]);
    if (compares) { r.compare = true; r.reference = as_float(*arg(in, 3)); }
    if (projected) {                                          // the last coordinate divides the others, and with them the reference (Vulkan, "Projection Operation")
        const float q = as_float(at[axes]);
        for (uint32_t i = 0; i < axes; ++i) r.at[i] /= q;
        r.reference /= q;
    }
    if (implicit) {
        if (stop_for_changes(r.at.data(), axes)) return;
        r.has_gradient = changes_known_;
        r.dx = dx_;
        r.dy = dy_;
    }
    image_operands(in, compares ? 4 : 3, type, r);
    put_texel(in, type, r);
}

void Machine::gather(const Instruction& in) {
    const uint32_t* image = arg(in, 1);
    const Type& type = p_.type(p_.type_of(in.args[0]).element);
    SampleRequest r = request(image, image + 2, type);
    const uint32_t* at = arg(in, 2);
    for (uint32_t i = 0; i < image_coordinates(type) + (type.arrayed ? 1 : 0); ++i) r.at[i] = as_float(at[i]);
    r.gather = true;
    if (in.op == OpImageDrefGather) { r.compare = true; r.reference = as_float(*arg(in, 3)); }
    else r.component = *arg(in, 3);
    const uint32_t* four = image_operands(in, 4, type, r);
    if (!four) { put_texel(in, type, r); return; }
    // Four offsets: each component of the result is the last texel, (0,0), of a gather with one of them.
    uint32_t* to = out(in);
    for (uint32_t i = 0; i < 4; ++i) {
        r.offset = {int32_t(four[2 * i]), int32_t(four[2 * i + 1]), 0};
        to[i] = texel(type, r)[3];
    }
}

void Machine::texel_access(const Instruction& in) {           // fetch, read and write: coordinates are texels
    const uint32_t* image = arg(in, 1);
    const Type& type = p_.type_of(in.args[0]);
    SampleRequest r = request(image, image, type);
    const uint32_t* at = arg(in, 2);
    for (uint32_t i = 0; i < image_coordinates(type) + (type.arrayed ? 1 : 0); ++i) r.at[i] = float(int32_t(at[i]));
    r.fetch = in.op == OpImageFetch;
    r.storage = !r.fetch;
    image_operands(in, in.op == OpImageWrite ? 4 : 3, type, r);
    if (in.op != OpImageWrite) { put_texel(in, type, r); return; }
    if (helper_) return;
    if (!io_.store) fail(in, "the invocation has no store()");
    Bits4 written{};
    std::copy_n(arg(in, 3), width(p_.ids[in.args[2]].type), written.begin());
    io_.store(r, written);
}

const ImageSize& Machine::size_of(const Instruction& in, const uint32_t* image) const {
    const uint32_t binding = p_.variables[image[0]].binding;
    const auto it = io_.images.find(binding);
    if (it == io_.images.end()) fail(in, "the invocation does not say how large the image of binding " + std::to_string(binding) + " is");
    return it->second;
}

void Machine::query(const Instruction& in) {
    const uint32_t* image = arg(in, 1);
    const ImageSize& size = size_of(in, image);
    uint32_t* to = out(in);
    const uint32_t axis[3] = {size.width, size.height, size.depth};
    if (in.op == OpImageQueryLevels) { *to = size.levels; return; }
    if (in.op == OpImageQuerySamples) { *to = size.samples; return; }
    if (in.op == OpImageQueryLod) {
        const Type& type = p_.type(p_.type_of(in.args[0]).element);
        if (type.dim == 3) fail(in, "of a cube is not known to the evaluator");      // which face, and how the direction lies on it
        const uint32_t* at = arg(in, 2), axes = image_coordinates(type);
        std::array<float, 4> coordinates{};
        for (uint32_t i = 0; i < axes; ++i) coordinates[i] = as_float(at[i]);
        if (stop_for_changes(coordinates.data(), axes)) return;
        double x = 0, y = 0;                                  // how many texels the next pixel is away
        for (uint32_t i = 0; i < std::min(axes, 3u); ++i) {
            const double texels = type.dim == 4 ? 1 : axis[i];
            x += dx_[i] * texels * dx_[i] * texels;
            y += dy_[i] * texels * dy_[i] * texels;
        }
        const double farthest = std::sqrt(std::max(x, y)), level = farthest > 0 ? std::log2(farthest) : 0;
        to[0] = as_bits(float(std::clamp(level, 0.0, double(size.levels ? size.levels - 1 : 0))));
        to[1] = as_bits(float(level));
        return;
    }
    const Type& type = p_.type_of(in.args[0]);
    const uint32_t axes = type.dim == 3 ? 2 : image_coordinates(type), level = in.op == OpImageQuerySizeLod ? std::min(*arg(in, 2), 31u) : 0;
    for (uint32_t i = 0; i < axes; ++i) to[i] = std::max(axis[i] >> level, 1u);
    if (type.arrayed) to[axes] = size.layers;
}

bool Machine::image(const Instruction& in) {
    switch (in.op) {
        case OpSampledImage: std::copy_n(arg(in, 1), 2, out(in)); std::copy_n(arg(in, 2), 2, out(in) + 2); return true;
        case OpImage: std::copy_n(arg(in, 1), 2, out(in)); return true;
        case OpImageSampleImplicitLod: case OpImageSampleExplicitLod: case OpImageSampleDrefImplicitLod: case OpImageSampleDrefExplicitLod: case OpImageSampleProjImplicitLod:
        case OpImageSampleProjExplicitLod: case OpImageSampleProjDrefImplicitLod: case OpImageSampleProjDrefExplicitLod: sample(in); return true;
        case OpImageGather: case OpImageDrefGather: gather(in); return true;
        case OpImageFetch: case OpImageRead: case OpImageWrite: texel_access(in); return true;
        case OpImageQuerySizeLod: case OpImageQuerySize: case OpImageQueryLod: case OpImageQueryLevels: case OpImageQuerySamples: query(in); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
