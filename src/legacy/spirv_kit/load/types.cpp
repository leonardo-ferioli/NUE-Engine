#include "load/reader.hpp"

#include <algorithm>

namespace nue::legacy::spirv::detail {
namespace {
constexpr uint64_t kLargestValue = 1 << 24;                          // words: more is a damaged length
constexpr uint32_t kDeepest = 255;                                   // of the specification's universal limits
}

Type& Reader::new_type(const Instruction& in, Kind kind) {
    IdInfo& info = define(in, in.result, What::Type);
    info.slot = uint32_t(p_.types.size());
    Type& t = p_.types.emplace_back();
    t.id = in.result;
    t.kind = kind;
    t.opaque = is_opaque(t);
    return t;
}

const Type& Reader::known_type(const Instruction& in, Id id) {
    if (!p_.is(id, What::Type)) refuse(in, p_.show(id) + " is no type");
    return p_.type(id);
}

bool Reader::type(const Instruction& in) {
    if (in.op < OpTypeVoid || in.op > OpTypeFunction) return false;
    // Numbers, vectors, matrices, images: declaring one a second time is an error, since the two would be different types.
    if (in.op != OpTypeArray && in.op != OpTypeRuntimeArray && in.op != OpTypeStruct && in.op != OpTypePointer) {
        std::vector<uint32_t> key{in.op};
        key.insert(key.end(), in.args.begin(), in.args.end());
        const auto [it, fresh] = seen_types_.try_emplace(std::move(key), in.result);
        if (!fresh) refuse(in, "the same type as " + p_.show(it->second));
    }
    switch (in.op) {
        case OpTypeVoid: new_type(in, Kind::Void); return true;
        case OpTypeBool: new_type(in, Kind::Bool).words = 1; return true;
        case OpTypeInt: numbers_type(in, Kind::Int); return true;
        case OpTypeFloat: numbers_type(in, Kind::Float); return true;
        case OpTypeVector: case OpTypeMatrix: vector_type(in); return true;
        case OpTypeImage: image_type(in); return true;
        case OpTypeSampler: new_type(in, Kind::Sampler).words = 2; return true;
        case OpTypeSampledImage: {
            const Type& image = known_type(in, in.args[0]);
            if (image.kind != Kind::Image) refuse(in, p_.describe(in.args[0]) + " is no image");
            if (image.sampled == 2 || image.dim == 5 || image.dim == 6) refuse(in, "an image that no sampler reads");
            Type& t = new_type(in, Kind::SampledImage);
            t.element = in.args[0];
            t.words = 4;
            return true;
        }
        case OpTypeArray: case OpTypeRuntimeArray: array_type(in); return true;
        case OpTypeStruct: struct_type(in); return true;
        case OpTypePointer: pointer_type(in); return true;
        case OpTypeFunction: function_type(in); return true;
        default: refuse(in, "is not known to the evaluator");
    }
}

void Reader::numbers_type(const Instruction& in, Kind kind) {
    if (in.args[0] != 32) refuse(in, std::to_string(in.args[0]) + " bits: the evaluator knows numbers of 32 bits");
    if (kind == Kind::Int && in.args[1] > 1) refuse(in, "signedness " + std::to_string(in.args[1]));
    if (kind == Kind::Float && in.args.size() > 1) refuse(in, "another encoding than IEEE 754");
    Type& t = new_type(in, kind);
    t.words = 1;
    t.is_signed = kind == Kind::Float || in.args[1] == 1;
}

void Reader::vector_type(const Instruction& in) {
    const Type& part = known_type(in, in.args[0]);
    const bool vector = in.op == OpTypeVector;
    if (vector && !is_scalar(part)) refuse(in, "components of " + p_.describe(in.args[0]));
    if (!vector && (part.kind != Kind::Vector || p_.type(part.element).kind != Kind::Float)) refuse(in, "columns of " + p_.describe(in.args[0]));
    if (in.args[1] < 2 || in.args[1] > 4) refuse(in, std::to_string(in.args[1]) + (vector ? " components" : " columns"));
    Type& t = new_type(in, vector ? Kind::Vector : Kind::Matrix);
    t.element = in.args[0];
    t.count = in.args[1];
    t.words = t.count * part.words;
}

void Reader::image_type(const Instruction& in) {
    const Type& texel = known_type(in, in.args[0]);
    if (texel.kind != Kind::Int && texel.kind != Kind::Float) refuse(in, "texels of " + p_.describe(in.args[0]));
    if (in.args[1] > 6) refuse(in, "dimension " + std::to_string(in.args[1]));
    if (in.args[2] > 2 || in.args[3] > 1 || in.args[4] > 1 || in.args[5] > 2) refuse(in, "a number among depth, arrayed, multisampled and sampled that does not exist");
    if (in.args.size() > 7) refuse(in, "an access qualifier, which is for kernels");
    Type& t = new_type(in, Kind::Image);
    t.element = in.args[0];
    t.dim = in.args[1];
    t.depth = in.args[2];
    t.arrayed = in.args[3] != 0;
    t.multisampled = in.args[4] != 0;
    t.sampled = in.args[5];
    t.format = in.args[6];
    t.words = 2;
}

void Reader::array_type(const Instruction& in) {
    const Type& part = known_type(in, in.args[0]);
    if (part.kind == Kind::Void || part.kind == Kind::RuntimeArray || part.kind == Kind::Function || part.kind == Kind::Pointer) refuse(in, "elements of " + p_.describe(in.args[0]));
    if (part.nested >= kDeepest) refuse(in, "more than 255 types in one another");
    uint32_t count = 0;
    if (in.op == OpTypeArray) {
        const Id length = in.args[1];
        if (!p_.is(length, What::Constant) || p_.type_of(length).kind != Kind::Int) refuse(in, "its length " + p_.show(length) + " is no constant integer");
        count = p_.constant_word(length);
        if (!count || (p_.type_of(length).is_signed && int32_t(count) < 0)) refuse(in, "a length of " + std::to_string(int32_t(count)));
    }
    if (uint64_t(count) * std::max(part.words, 1u) > kLargestValue) refuse(in, std::to_string(count) + " elements are too many for the evaluator");
    const uint32_t stride = p_.decoration(in.result).array_stride;
    Type& t = new_type(in, in.op == OpTypeArray ? Kind::Array : Kind::RuntimeArray);
    t.element = in.args[0];
    t.count = count;
    t.words = count * part.words;
    t.array_stride = stride;
    t.endless = part.endless || t.kind == Kind::RuntimeArray;
    t.opaque = part.opaque;
    t.nested = part.nested + 1;
}

void Reader::struct_type(const Instruction& in) {
    Type made;
    uint64_t words = 0;
    for (uint32_t i = 0; i < in.args.size(); ++i) {
        const Type& part = known_type(in, in.args[i]);
        if (part.kind == Kind::Void || part.kind == Kind::Function || part.kind == Kind::Pointer || part.opaque) refuse(in, "member " + std::to_string(i) + " is a " + p_.describe(in.args[i]));
        if (part.nested >= kDeepest) refuse(in, "more than 255 types in one another");
        made.endless |= part.endless;
        made.nested = std::max(made.nested, part.nested);
        made.members.push_back(in.args[i]);
        made.starts.push_back(uint32_t(words));
        const auto it = p_.member_decorations.find({in.result, i});
        made.member_decorations.push_back(it == p_.member_decorations.end() ? Decorations{} : it->second);
        words += part.words;
        if (words > kLargestValue) refuse(in, "too large for the evaluator");
    }
    if (const auto it = p_.member_decorations.lower_bound({in.result, uint32_t(in.args.size())}); it != p_.member_decorations.end() && it->first.first == in.result)
        refuse(in, "member " + std::to_string(it->first.second) + " is decorated, and it has " + std::to_string(in.args.size()));
    const Decorations& d = p_.decoration(in.result);
    Type& t = new_type(in, Kind::Struct);
    t.members = std::move(made.members);
    t.starts = std::move(made.starts);
    t.member_decorations = std::move(made.member_decorations);
    t.words = uint32_t(words);
    t.endless = made.endless;
    t.nested = made.nested + 1;
    t.block = d.block;
    t.buffer_block = d.buffer_block;
}

void Reader::pointer_type(const Instruction& in) {
    switch (in.args[0]) {
        case UniformConstant: case Input: case Uniform: case Output: case Workgroup: case Private: case Function: case Image: case StorageBuffer: break;
        default: {
            const char* name = isa::name_of('S', in.args[0]);
            refuse(in, "storage class " + (name ? std::string(name) : std::to_string(in.args[0])) + " is not known to the evaluator");
        }
    }
    if (const Kind held = known_type(in, in.args[1]).kind; held == Kind::Function || held == Kind::Pointer) refuse(in, "a pointer to a " + p_.describe(in.args[1]));
    Type& t = new_type(in, Kind::Pointer);
    t.storage = in.args[0];
    t.element = in.args[1];
    t.words = 3;
}

void Reader::function_type(const Instruction& in) {
    // A pointer is made by a variable, an access chain or a parameter; one that comes back from a function would need the capability VariablePointers.
    if (const Kind given = known_type(in, in.args[0]).kind; given == Kind::Function || given == Kind::Pointer) refuse(in, "a function that returns a " + p_.describe(in.args[0]));
    std::vector<Id> parameters(in.args.begin() + 1, in.args.end());
    for (const Id id : parameters)
        if (const Kind taken = known_type(in, id).kind; taken == Kind::Void || taken == Kind::Function) refuse(in, "a parameter that is a " + p_.describe(id));
    Type& t = new_type(in, Kind::Function);
    t.element = in.args[0];
    t.members = std::move(parameters);
}

}  // namespace nue::legacy::spirv::detail
