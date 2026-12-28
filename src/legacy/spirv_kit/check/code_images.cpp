// Images: what may be read how, and the operands that go with it.
#include "check/code.hpp"

namespace nue::legacy::spirv::detail {
namespace {

constexpr uint32_t kCube = 3, kRect = 4;
bool has_levels(const Type& image) { return image.dim <= kCube && !image.multisampled; }
bool is_implicit(uint32_t op) { return op == OpImageSampleImplicitLod || op == OpImageSampleDrefImplicitLod || op == OpImageSampleProjImplicitLod || op == OpImageSampleProjDrefImplicitLod; }

}  // namespace

const Type& CodeCheck::image_type(uint32_t n, bool with_sampler) const {
    const Type& t = type(n);
    if (t.kind != (with_sampler ? Kind::SampledImage : Kind::Image)) wrong_operand(n, with_sampler ? "a sampled image" : "an image");
    return with_sampler ? p_.type(t.element) : t;
}

void CodeCheck::coordinates(uint32_t n, const Type& image, Kind kind, uint32_t more) const {
    const Numbers x = numbers_of(n);
    const uint32_t needed = image_coordinates(image) + (image.arrayed ? 1 : 0) + more;
    if (x.kind != kind || x.count < needed) wrong_operand(n, std::to_string(needed) + (kind == Kind::Float ? " floats" : " integers"));
}

void CodeCheck::texel(Id id, const Type& image) const {
    const Type& t = p_.type(id);
    if (t.kind != Kind::Vector || t.count != 4 || t.element != image.element) wrong("its texel is a " + p_.describe(id) + ", not a vec4 of " + p_.describe(image.element));
}

// The mask is operand n; what its bits bring follows, from the lowest bit up.
void CodeCheck::image_operands(uint32_t n, const Type& image) const {
    const uint32_t op = in_->op, mask = n <= in_->args.size() ? in_->args[n - 1] : 0;
    const bool gather = op == OpImageGather || op == OpImageDrefGather, sampling = op >= OpImageSampleImplicitLod && op <= OpImageSampleProjDrefExplicitLod;
    const bool implicit = is_implicit(op);
    uint32_t at = n + 1;
    const auto offsets = [&](uint32_t operand) {
        if (image.dim >= kCube && image.dim != kRect) wrong("an offset into a " + p_.describe(image.id) + " that is a cube or a buffer");
        numeric(operand, Kind::Int, image_coordinates(image));
    };
    if (sampling && !implicit && !(mask & IoLod) == !(mask & IoGrad)) wrong("it needs either Lod or Grad");
    if (mask & IoBias) {
        if (!implicit || !has_levels(image)) wrong("Bias has no place here");
        numeric(at++, Kind::Float, 1);
    }
    if (mask & IoLod) {
        if (implicit || gather || !has_levels(image) || op == OpImageRead || op == OpImageWrite) wrong("Lod has no place here");
        numeric(at++, sampling ? Kind::Float : Kind::Int, 1);
    }
    if (mask & IoGrad) {
        if (!sampling || implicit || image.multisampled) wrong("Grad has no place here");
        numeric(at++, Kind::Float, image_coordinates(image));
        numeric(at++, Kind::Float, image_coordinates(image));
    }
    if (mask & IoConstOffset) {
        if (!p_.is(id(at), What::Constant)) wrong("ConstOffset " + p_.show(id(at)) + " is no constant");
        offsets(at++);
    }
    if (mask & IoOffset) {
        if (!gather) wrong("Offset is for gathering only; ConstOffset takes a constant");
        offsets(at++);
    }
    if (mask & IoConstOffsets) {
        const Type& t = type(at);
        if (!gather || (mask & (IoOffset | IoConstOffset))) wrong("ConstOffsets has no place here");
        if (!p_.is(id(at), What::Constant) || t.kind != Kind::Array || t.count != 4 || numbers(p_, t.element).kind != Kind::Int || numbers(p_, t.element).count != 2) wrong_operand(at, "a constant array of four offsets");
        ++at;
    }
    if (!(mask & IoSample) != !image.multisampled) wrong(image.multisampled ? "a multisampled image without Sample" : "Sample of an image that has one for each texel");
    if (mask & IoSample) {
        if (sampling || gather) wrong("a multisampled image cannot be sampled, only fetched");
        numeric(at++, Kind::Int, 1);
    }
    if (mask & IoMinLod) {
        if (!implicit && !(mask & IoGrad)) wrong("MinLod has no place here");
        numeric(at++, Kind::Float, 1);
    }
}

void CodeCheck::sample() {
    const uint32_t op = in_->op;
    const Type& image = image_type(1, true);
    const bool projected = op >= OpImageSampleProjImplicitLod, compares = op == OpImageSampleDrefImplicitLod || op == OpImageSampleDrefExplicitLod
        || op == OpImageSampleProjDrefImplicitLod || op == OpImageSampleProjDrefExplicitLod;
    if (is_implicit(op) && p_.model != kFragment) wrong("only a fragment shader knows how large a pixel is in the texture; others give the level of detail");
    if (projected && (image.arrayed || image.dim == kCube)) wrong("projected coordinates into an array or a cube");
    coordinates(2, image, Kind::Float, projected ? 1 : 0);
    if (compares) {
        numeric(3, Kind::Float, 1);
        if (in_->type != image.element) wrong("its result is a " + p_.describe(in_->type) + ", not one " + p_.describe(image.element));
    } else texel(in_->type, image);
    image_operands(compares ? 4 : 3, image);
}

void CodeCheck::query() {
    const auto whole = [&](uint32_t count) { if (const Numbers r = result(Kind::Int); r.count != count) wrong("its result is a " + p_.describe(in_->type) + ", not " + std::to_string(count) + " integers"); };
    const auto axes = [&](const Type& image) { return (image.dim == kCube ? 2 : image_coordinates(image)) + (image.arrayed ? 1 : 0); };
    if (in_->op == OpImageQueryLod) {
        const Type& image = image_type(1, true);
        if (p_.model != kFragment) wrong("only in a fragment shader");
        const Numbers x = numbers_of(2);
        if (x.kind != Kind::Float || x.count < image_coordinates(image)) wrong_operand(2, std::to_string(image_coordinates(image)) + " floats");
        if (result(Kind::Float).count != 2) wrong("its result is a " + p_.describe(in_->type));
        return;
    }
    const Type& image = image_type(1, false);
    switch (in_->op) {
        case OpImageQuerySizeLod:
            if (!has_levels(image) || image.sampled != 1) wrong("an image without levels: OpImageQuerySize is for those");
            numeric(2, Kind::Int, 1);
            whole(axes(image));
            break;
        case OpImageQuerySize:
            if (has_levels(image) && image.sampled == 1) wrong("an image with levels: OpImageQuerySizeLod is for those");
            whole(axes(image));
            break;
        case OpImageQueryLevels: if (!has_levels(image)) wrong("an image without levels"); whole(1); break;
        default: if (!image.multisampled) wrong("an image that is not multisampled"); whole(1); break;
    }
}

bool CodeCheck::image() {
    const Instruction& in = *in_;
    if (in.op < OpSampledImage || in.op > OpImageQuerySamples) return false;
    if (in.op >= OpImageSampleImplicitLod && in.op <= OpImageSampleProjDrefExplicitLod) { sample(); return true; }
    switch (in.op) {
        case OpSampledImage: {
            const Type &t = p_.type(in.type), &image = image_type(1, false);
            if (t.kind != Kind::SampledImage || t.element != image.id) wrong("its result is a " + p_.describe(in.type) + " of another image");
            if (type(2).kind != Kind::Sampler) wrong_operand(2, "a sampler");
            return true;
        }
        case OpImage: if (image_type(1, true).id != in.type) wrong("its result is a " + p_.describe(in.type)); return true;
        case OpImageGather: case OpImageDrefGather: {
            const Type& image = image_type(1, true);
            if (image.dim != 1 && image.dim != kCube && image.dim != kRect) wrong("only from an image of two dimensions or a cube");
            coordinates(2, image, Kind::Float, 0);
            if (in.op == OpImageDrefGather) numeric(3, Kind::Float, 1);
            else if (constant_number(3) > 3) wrong("component " + std::to_string(constant_number(3)));
            texel(in.type, image);
            image_operands(4, image);
            return true;
        }
        case OpImageFetch: {
            const Type& image = image_type(1, false);
            if (image.sampled != 1 || image.dim == kCube) wrong("a storage image or a cube");
            coordinates(2, image, Kind::Int, 0);
            texel(in.type, image);
            image_operands(3, image);
            return true;
        }
        case OpImageRead: case OpImageWrite: {
            const Type& image = image_type(1, false);
            if (image.sampled != 2) wrong("an image that is not for storage");
            coordinates(2, image, Kind::Int, 0);
            if (in.op == OpImageRead) texel(in.type, image);
            else if (type(3).kind != Kind::Vector ? type_id(3) != image.element : type(3).element != image.element) wrong_operand(3, "a texel of " + p_.describe(image.element));
            image_operands(in.op == OpImageRead ? 3 : 4, image);
            return true;
        }
        case OpImageQuerySizeLod: case OpImageQuerySize: case OpImageQueryLod: case OpImageQueryLevels: case OpImageQuerySamples: query(); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
