// Constants, whose words are worked out while reading, and the variables that live as long as the shader runs.
#include "load/reader.hpp"

namespace nue::legacy::spirv::detail {
namespace {

constexpr uint32_t kLargestStage = 4096;                             // words

Kind bottom_kind(const Program& p, const Type& t) {
    const Type* at = &t;
    while (at->kind == Kind::Vector || at->kind == Kind::Matrix || at->kind == Kind::Array) at = &p.type(at->element);
    return at->kind;
}

struct Spreader {
    const Program& p;
    Variable& v;

    Leaf leaf(const Type& t, uint32_t& word) const {
        Leaf l;
        l.first = word;
        l.count = t.words;
        l.kind = bottom_kind(p, t);
        l.at = v.at;
        word += t.words;
        return l;
    }
    // Locations go on from one vector to the next; a matrix takes one for each column, an array for each element what one needs.
    void spread(const Type& t, uint32_t& location, uint32_t component, uint32_t index, uint32_t& word) {
        if (t.kind == Kind::Matrix || t.kind == Kind::Array) {
            for (uint32_t i = 0; i < t.count; ++i) spread(p.type(t.element), location, component, index, word);
            return;
        }
        if (t.kind == Kind::Struct) { members(t, location, index, word); return; }
        Leaf l = leaf(t, word);
        l.location = location;
        l.component = component == kNone ? 0 : component;
        l.index = index;
        if (location != kNone) ++location;
        v.leaves.push_back(l);
    }
    void members(const Type& t, uint32_t& location, uint32_t index, uint32_t& word) {
        for (size_t i = 0; i < t.members.size(); ++i) {
            const Decorations& d = t.member_decorations[i];
            const Type& part = p.type(t.members[i]);
            if (d.builtin != kNone) {
                Leaf l = leaf(part, word);
                l.builtin = d.builtin;
                v.leaves.push_back(l);
                continue;
            }
            if (d.location != kNone) location = d.location;
            spread(part, location, d.component, index, word);
        }
    }
};

}  // namespace

bool Reader::constant(const Instruction& in) {
    const auto add = [&](const std::vector<uint32_t>& words) {
        IdInfo& info = define(in, in.result, What::Constant);
        info.type = in.type;
        info.slot = uint32_t(p_.constants.size());
        p_.constants.insert(p_.constants.end(), words.begin(), words.end());
    };
    const auto wants = [&](bool fits) { if (!fits) refuse(in, "its type is " + p_.describe(in.type)); };
    switch (in.op) {
        case OpConstantTrue: case OpConstantFalse: case OpSpecConstantTrue: case OpSpecConstantFalse:
            wants(p_.type(in.type).kind == Kind::Bool);
            add({in.op == OpConstantTrue || in.op == OpSpecConstantTrue ? 1u : 0u});
            return true;
        case OpConstant: case OpSpecConstant:
            wants(p_.type(in.type).kind == Kind::Int || p_.type(in.type).kind == Kind::Float);
            if (in.args.size() != 1) refuse(in, "more than one word for 32 bits");
            add({in.args[0]});
            return true;
        case OpConstantNull: case OpUndef: {
            const Type& t = p_.type(in.type);
            wants(t.kind != Kind::Void && t.kind != Kind::Function && t.kind != Kind::Pointer && !t.endless && !t.opaque);
            add(std::vector<uint32_t>(t.words));
            return true;
        }
        case OpConstantComposite: case OpSpecConstantComposite: composite(in); return true;
        default: return false;
    }
}

void Reader::composite(const Instruction& in) {
    const Type& t = p_.type(in.type);
    if (t.kind != Kind::Vector && t.kind != Kind::Matrix && t.kind != Kind::Array && t.kind != Kind::Struct) refuse(in, "its type is " + p_.describe(in.type));
    const size_t wanted = t.kind == Kind::Struct ? t.members.size() : t.count;
    if (in.args.size() != wanted) refuse(in, std::to_string(in.args.size()) + " parts for " + p_.describe(in.type));
    std::vector<uint32_t> words;
    for (size_t i = 0; i < in.args.size(); ++i) {
        const Id part = in.args[i], type = t.kind == Kind::Struct ? t.members[i] : t.element;
        if (!p_.is(part, What::Constant)) refuse(in, p_.show(part) + " is no constant");
        if (p_.ids[part].type != type) refuse(in, "part " + std::to_string(i) + " is a " + p_.describe(p_.ids[part].type) + ", not a " + p_.describe(type));
        const auto from = p_.constants.begin() + p_.ids[part].slot;
        words.insert(words.end(), from, from + p_.type(type).words);
    }
    IdInfo& info = define(in, in.result, What::Constant);
    info.type = in.type;
    info.slot = uint32_t(p_.constants.size());
    p_.constants.insert(p_.constants.end(), words.begin(), words.end());
}

void Reader::global_variable(const Instruction& in) {
    const Type& pointer = p_.type(in.type);
    if (pointer.kind != Kind::Pointer) refuse(in, "its type is " + p_.describe(in.type) + ", no pointer");
    if (pointer.storage != in.args[0]) refuse(in, "its storage class is not that of its type");
    if (in.args[0] == Function || in.args[0] == Image) refuse(in, "storage class " + std::string(isa::name_of('S', in.args[0])) + " outside a function");
    Variable v;
    v.id = in.result;
    v.type = pointer.element;
    v.at = in.at;
    v.storage = in.args[0];
    const Decorations& d = p_.decoration(v.id);
    v.binding = d.binding;
    v.set = d.set;
    const Type& t = p_.type(v.type);
    v.read_only = d.non_writable || v.storage == Input || v.storage == UniformConstant || (v.storage == Uniform && t.kind == Kind::Struct && t.block);
    const bool stage = v.storage == Input || v.storage == Output;
    if (t.opaque && v.storage != UniformConstant) refuse(in, "a " + p_.describe(v.type) + " outside storage class UniformConstant");
    if (t.endless && (stage || v.storage == Private || v.storage == Workgroup)) refuse(in, "an array without a length outside a buffer");
    if (stage && t.words > kLargestStage) refuse(in, "a " + p_.describe(v.type) + " is more than one stage can give to the next");
    if (in.args.size() > 1) {
        v.initializer = in.args[1];
        if (!p_.is(v.initializer, What::Constant)) refuse(in, "its initial value " + p_.show(v.initializer) + " is no constant");
        if (p_.ids[v.initializer].type != v.type) refuse(in, "its initial value is a " + p_.describe(p_.ids[v.initializer].type) + ", not a " + p_.describe(v.type));
        if (v.storage != Private && v.storage != Output) refuse(in, "an initial value in storage class " + std::string(isa::name_of('S', v.storage)));
    }
    if (stage) {
        Spreader s{p_, v};
        uint32_t word = 0, location = d.location;
        if (d.builtin != kNone) {
            Leaf l = s.leaf(t, word);
            l.builtin = d.builtin;
            v.leaves.push_back(l);
        } else s.spread(t, location, d.component, d.index, word);
    }
    IdInfo& info = define(in, in.result, What::Global);
    info.type = in.type;
    info.slot = uint32_t(p_.constants.size());
    p_.constants.insert(p_.constants.end(), {uint32_t(p_.variables.size()), 0, 0});
    p_.variables.push_back(std::move(v));
}

}  // namespace nue::legacy::spirv::detail
