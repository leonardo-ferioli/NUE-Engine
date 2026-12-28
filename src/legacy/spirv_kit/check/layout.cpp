// Where the members of a buffer lie. Uniform blocks follow std140, storage buffers std430, both as Vulkan 1.1 takes them (its chapter "Offset and Stride Assignment"):
// a vector may lie at any multiple of 4 as long as it does not cross a boundary of 16 bytes.
#include "check/check.hpp"

#include <algorithm>

namespace nue::legacy::spirv::detail {
namespace {

struct Layout {
    const Program& p;
    const Variable& v;
    bool uniform;                                                      // arrays and structs at multiples of 16

    [[noreturn]] void wrong(const std::string& text) const { fail(v.at, "OpVariable: buffer " + p.show(v.id) + ": " + text); }

    static uint32_t vector_alignment(uint32_t count) { return count == 1 ? 4 : count == 2 ? 8 : 16; }
    // How the numbers of a matrix lie: as so many vectors of so many components.
    static std::pair<uint32_t, uint32_t> vectors(const Program& p, const Type& t, bool row_major) {
        const uint32_t rows = p.type(t.element).count;
        return row_major ? std::pair{rows, t.count} : std::pair{t.count, rows};
    }

    uint32_t base_alignment(const Type& t, bool row_major) const {
        switch (t.kind) {
            case Kind::Vector: return vector_alignment(t.count);
            case Kind::Matrix: return vector_alignment(vectors(p, t, row_major).second);
            case Kind::Array: case Kind::RuntimeArray: return base_alignment(p.type(t.element), row_major);
            case Kind::Struct: {
                uint32_t a = 4;
                for (size_t i = 0; i < t.members.size(); ++i) a = std::max(a, base_alignment(p.type(t.members[i]), t.member_decorations[i].row_major));
                return a;
            }
            default: return 4;
        }
    }
    uint32_t alignment(const Type& t, bool row_major) const {
        if (t.kind == Kind::Vector || is_scalar(t)) return 4;            // vectors: see straddles()
        const uint32_t a = base_alignment(t, row_major);
        return uniform ? (a + 15) & ~15u : a;
    }
    uint64_t size(const Type& t, const Decorations& d) const {
        switch (t.kind) {
            case Kind::Vector: return 4 * t.count;
            case Kind::Matrix: { const auto [n, components] = vectors(p, t, d.row_major); return uint64_t(d.matrix_stride) * (n - 1) + 4 * components; }
            case Kind::Array: return uint64_t(t.array_stride) * (t.count - 1) + size(p.type(t.element), d);
            case Kind::RuntimeArray: return 0;
            case Kind::Struct: {
                uint64_t end = 0;
                for (size_t i = 0; i < t.members.size(); ++i) end = std::max(end, t.member_decorations[i].offset + size(p.type(t.members[i]), t.member_decorations[i]));
                return end;
            }
            default: return 4;
        }
    }
    static bool straddles(const Type& t, uint64_t at) { return t.kind == Kind::Vector && at / 16 != (at + 4 * t.count - 1) / 16; }

    // `at`: where it lies, from the beginning of the buffer or of the array's element that it is in.
    void type(const Type& t, const Decorations& d, uint64_t at, const std::string& where) const {
        if (at % alignment(t, d.row_major)) wrong(where + " at " + std::to_string(at) + " is not at a multiple of " + std::to_string(alignment(t, d.row_major)));
        if (straddles(t, at)) wrong(where + " at " + std::to_string(at) + " crosses a boundary of 16 bytes");
        if (t.kind == Kind::Matrix) {
            if (d.row_major == d.col_major) wrong(where + " is a matrix, and is neither RowMajor nor ColMajor, or both");
            const uint32_t a = alignment(t, d.row_major);
            if (!d.matrix_stride || d.matrix_stride % a) wrong(where + ": MatrixStride " + std::to_string(d.matrix_stride) + " is no multiple of " + std::to_string(a));
        } else if (t.kind == Kind::Array || t.kind == Kind::RuntimeArray) {
            const Type& part = p.type(t.element);
            const uint32_t a = alignment(t, d.row_major);
            if (!t.array_stride) wrong(where + " is an array without an ArrayStride");
            if (t.array_stride % a) wrong(where + ": ArrayStride " + std::to_string(t.array_stride) + " is no multiple of " + std::to_string(a));
            if (t.array_stride < size(part, d)) wrong(where + ": ArrayStride " + std::to_string(t.array_stride) + " is less than an element");
            if (part.kind == Kind::RuntimeArray) wrong(where + " is an array of arrays without a length");
            type(part, d, at, where + "[0]");
        } else if (t.kind == Kind::Struct) members(t, at, where);
        else if (t.kind == Kind::Bool || is_opaque(t) || t.kind == Kind::Pointer) wrong(where + " is a " + p.describe(t.id) + ", which has no place in a buffer");
    }

    void members(const Type& t, uint64_t at, const std::string& where) const {
        std::vector<uint32_t> order(t.members.size());
        for (uint32_t i = 0; i < order.size(); ++i) {
            order[i] = i;
            if (t.member_decorations[i].offset == kNone) wrong(where + ": member " + std::to_string(i) + " has no Offset");
        }
        std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return t.member_decorations[a].offset < t.member_decorations[b].offset; });
        uint64_t end = 0;                                              // of the members before
        for (size_t n = 0; n < order.size(); ++n) {
            const uint32_t i = order[n];
            const Type& part = p.type(t.members[i]);
            const Decorations& d = t.member_decorations[i];
            const std::string name = where + ": member " + std::to_string(i);
            if (part.kind == Kind::RuntimeArray && (n + 1 != order.size() || uniform || &t != &p.type(v.type))) wrong(name + " is an array without a length and not the last member of a storage buffer");
            if (d.offset < end) wrong(name + " at " + std::to_string(d.offset) + " lies in the member before it, which goes to " + std::to_string(end));
            type(part, d, at + d.offset, name);
            end = d.offset + size(part, d);
            // Nothing may lie between the end of an array, struct or matrix and the next multiple of its alignment.
            if (part.kind == Kind::Array || part.kind == Kind::Struct || part.kind == Kind::Matrix) { const uint64_t a = alignment(part, d.row_major); end = (end + a - 1) / a * a; }
        }
    }
};

}  // namespace

void check_layouts(const Program& p) {
    for (const Variable& v : p.variables) {
        if (v.storage != Uniform && v.storage != StorageBuffer) continue;
        const Type& t = p.type(v.type);
        Layout{p, v, v.storage == Uniform && t.block}.members(t, 0, "its struct");
    }
}

}  // namespace nue::legacy::spirv::detail
