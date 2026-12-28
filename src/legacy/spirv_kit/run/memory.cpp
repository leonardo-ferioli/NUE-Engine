// Loads, stores and the way to a part of a variable.
#include "run/machine.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::spirv::detail {
namespace {

constexpr uint64_t kFar = 0xfffffff0;                         // a place that no buffer has: what an offset too large for a pointer becomes

std::string place(const Program& p, const Variable* v) { return v ? p.show(v->id) : std::string("a variable of a function"); }

}  // namespace

std::byte* Machine::bytes_at(const Instruction& in, const Object& o, uint64_t at, bool writing) {
    const auto buffer = [&] { return "the buffer of binding " + std::to_string(o.variable->binding); };
    if (!o.bytes || at + 4 > o.bytes->size()) {
        if (io_.robust) return nullptr;
        if (!o.bytes) fail(in, buffer() + " was not given");
        fail(in, std::string(writing ? "writes" : "reads") + " byte " + std::to_string(at) + " of " + buffer() + ", which has " + std::to_string(o.bytes->size()));
    }
    if (writing && helper_) return nullptr;                   // a demoted pixel leaves no trace
    return o.bytes->data() + at;
}

void Machine::read(const Instruction& in, const uint32_t* pointer, Id type, uint32_t* to) {
    const Object& o = objects_[pointer[0]];
    const Type& t = p_.type(type);
    if (o.variable && o.variable->storage == UniformConstant) {     // the value of an image is where it is
        to[0] = pointer[0]; to[1] = pointer[1];
        if (t.kind == Kind::SampledImage) { to[2] = pointer[0]; to[3] = pointer[1]; }
        return;
    }
    if (!o.buffer) { std::copy_n(memory_.data() + o.first + pointer[1], t.words, to); return; }
    uint32_t word = 0;
    lay_out(p_, t, pointer[1], pointer[2], word, [&](uint32_t w, uint64_t at) {
        const std::byte* b = bytes_at(in, o, at, false);
        to[w] = 0;
        if (b) std::memcpy(to + w, b, 4);
    });
}

void Machine::write(const Instruction& in, const uint32_t* pointer, Id type, const uint32_t* from) {
    const Object& o = objects_[pointer[0]];
    const Type& t = p_.type(type);
    if (!o.buffer) {
        const size_t at = o.first + pointer[1];
        std::copy_n(from, t.words, memory_.data() + at);
        if (o.variable) std::fill_n(stored_.data() + at, t.words, uint8_t(1));
        return;
    }
    uint32_t word = 0;
    lay_out(p_, t, pointer[1], pointer[2], word, [&](uint32_t w, uint64_t at) {
        if (std::byte* b = bytes_at(in, o, at, true)) std::memcpy(b, from + w, 4);
    });
}

void Machine::access_chain(const Instruction& in) {
    const uint32_t* base = arg(in, 1);
    const Object& o = objects_[base[0]];
    const bool opaque = o.variable && o.variable->storage == UniformConstant;
    uint64_t at = base[1];
    uint32_t layout = base[2];
    Id type = p_.type_of(in.args[0]).element;
    for (uint32_t n = 2; n <= in.args.size(); ++n) {
        const Type& t = p_.type(type);
        const uint32_t i = *arg(in, n);
        // Indices have a sign: a negative one is a very large one here, and outside of everything.
        if (t.kind != Kind::Struct && t.kind != Kind::RuntimeArray && i >= t.count && !(o.buffer && io_.robust && t.kind == Kind::Array))
            fail(in, "index " + std::to_string(int32_t(i)) + " into a " + p_.describe(type) + ", in " + place(p_, o.variable));
        const bool row_major = layout & kRowMajor;
        const uint32_t stride = layout & ~kRowMajor;
        switch (t.kind) {
            case Kind::Struct:
                at += o.buffer ? t.member_decorations[i].offset : t.starts[i];
                layout = o.buffer ? t.member_decorations[i].layout_word() : 0;
                type = t.members[i];
                continue;
            case Kind::Matrix:
                at += !o.buffer ? uint64_t(i) * p_.type(t.element).words : row_major ? 4 * uint64_t(i) : uint64_t(i) * stride;
                if (!row_major) layout = 0;                   // a column of a matrix that lies in rows has its components one stride apart
                break;
            case Kind::Vector:
                at += o.buffer ? uint64_t(i) * (row_major ? stride : 4) : i;
                layout = 0;
                break;
            default:
                at += uint64_t(i) * (o.buffer ? t.array_stride : opaque ? opaque_count(p_, p_.type(t.element)) : p_.type(t.element).words);
                break;
        }
        at = std::min(at, kFar);
        type = t.element;
    }
    uint32_t* to = out(in);
    const uint32_t object = base[0];
    to[0] = object;
    to[1] = uint32_t(std::min(at, kFar));
    to[2] = layout;
}

bool Machine::memory(const Instruction& in) {
    switch (in.op) {
        case OpVariable: {
            const Type& t = p_.type(p_.type(in.type).element);
            Object o;
            o.first = uint32_t(memory_.size());
            memory_.resize(memory_.size() + t.words);
            if (in.args.size() > 1) std::copy_n(arg(in, 2), t.words, memory_.data() + o.first);
            uint32_t* to = out(in);
            to[0] = uint32_t(objects_.size());
            to[1] = to[2] = 0;
            objects_.push_back(o);
            return true;
        }
        case OpLoad: read(in, arg(in, 1), in.type, out(in)); return true;
        case OpStore: write(in, arg(in, 1), p_.type_of(in.args[0]).element, arg(in, 2)); return true;
        case OpCopyMemory: {
            const Id type = p_.type_of(in.args[0]).element;
            scratch_.resize(p_.type(type).words);
            read(in, arg(in, 2), type, scratch_.data());
            write(in, arg(in, 1), type, scratch_.data());
            return true;
        }
        case OpAccessChain: case OpInBoundsAccessChain: access_chain(in); return true;
        case OpArrayLength: {
            const uint32_t* pointer = arg(in, 1);
            const Object& o = objects_[pointer[0]];
            const Type& t = p_.type(p_.type_of(in.args[0]).element);
            if (!o.bytes && !io_.robust) fail(in, "the buffer of binding " + std::to_string(o.variable->binding) + " was not given");
            const uint64_t before = uint64_t(pointer[1]) + t.member_decorations.back().offset, size = o.bytes ? o.bytes->size() : 0;
            *out(in) = size <= before ? 0 : uint32_t((size - before) / p_.type(t.members.back()).array_stride);
            return true;
        }
        default: return atomic(in);
    }
}

}  // namespace nue::legacy::spirv::detail
