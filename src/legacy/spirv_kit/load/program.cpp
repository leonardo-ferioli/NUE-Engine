#include "load/program.hpp"

#include "isa/opcodes.hpp"

namespace nue::legacy::spirv::detail {

void fail(uint32_t word, const std::string& text) { throw Fault{word, text}; }
void fail(const Instruction& in, const std::string& text) { throw Fault{in.at, isa::op_name(in.op) + ": " + text}; }

const Decorations& Program::decoration(Id id) const {
    static const Decorations none;
    const auto it = decorations.find(id);
    return it == decorations.end() ? none : it->second;
}

const Variable* Program::variable(Id id) const { return is(id, What::Global) ? &variables[constant_word(id)] : nullptr; }   // a pointer's first word is its object

std::string Program::show(Id id) const {
    const auto it = names.find(id);
    return "%" + std::to_string(id) + (it == names.end() || it->second.empty() ? "" : " (" + it->second + ")");
}

std::string Program::describe(Id id) const {
    if (!is(id, What::Type)) return show(id) + ", which is no type";
    const Type& t = type(id);
    const auto count = [&] { return std::to_string(t.count); };
    switch (t.kind) {
        case Kind::Void: return "void";
        case Kind::Bool: return "bool";
        case Kind::Int: return t.is_signed ? "int" : "uint";
        case Kind::Float: return "float";
        case Kind::Vector: return "vec" + count() + " of " + describe(t.element);
        case Kind::Matrix: return "matrix of " + count() + " columns, each a " + describe(t.element);
        case Kind::Image: return "image of " + describe(t.element);
        case Kind::Sampler: return "sampler";
        case Kind::SampledImage: return "sampled image";
        case Kind::Array: return "array of " + count() + " times " + describe(t.element);
        case Kind::RuntimeArray: return "array without a length of " + describe(t.element);
        case Kind::Struct: return "struct " + show(id);
        case Kind::Pointer: {
            const char* storage = isa::name_of('S', t.storage);
            return "pointer (" + std::string(storage ? storage : "storage class " + std::to_string(t.storage)) + ") to " + describe(t.element);
        }
        case Kind::Function: return "function type " + show(id);
    }
    return show(id);
}

Numbers numbers(const Program& p, Id id) {
    if (!p.is(id, What::Type)) return {};
    const Type& t = p.type(id);
    if (is_scalar(t)) return {t.kind, 1, t.is_signed};
    if (t.kind != Kind::Vector) return {};
    const Type& c = p.type(t.element);
    return {c.kind, t.count, c.is_signed};
}

uint32_t image_coordinates(const Type& image) {
    switch (image.dim) {
        case 0: case 5: return 1;                            // 1D, buffer
        case 2: case 3: return 3;                            // 3D, cube
        default: return 2;                                   // 2D, rectangle, subpass
    }
}

uint32_t opaque_count(const Program& p, const Type& t) { return t.kind == Kind::Array ? t.count * opaque_count(p, p.type(t.element)) : 1; }

}  // namespace nue::legacy::spirv::detail
