#include "type_info.hpp"
#include <string.h>

std::type_info::~type_info() = default;
bool std::type_info::same(const type_info& other) const { return name == other.name || !strcmp(name, other.name); }
bool std::type_info::catches(const type_info& thrown, void*&) const { return same(thrown); }

namespace __cxxabiv1 {

__class_type_info::~__class_type_info() = default;
__si_class_type_info::~__si_class_type_info() = default;
__vmi_class_type_info::~__vmi_class_type_info() = default;
__fundamental_type_info::~__fundamental_type_info() = default;
__pointer_type_info::~__pointer_type_info() = default;

void __class_type_info::visit(const void* object, bool open, Visitor& visitor) const { visitor.part(*this, object, open); }
void __si_class_type_info::visit(const void* object, bool open, Visitor& visitor) const {
    visitor.part(*this, object, open);
    base->visit(object, open, visitor);
}
void __vmi_class_type_info::visit(const void* object, bool open, Visitor& visitor) const {
    visitor.part(*this, object, open);
    for (uint32_t n = 0; n < count; ++n) {
        const Base& b = bases[n];
        const char* at = static_cast<const char*>(object);
        if (at) {
            int64_t offset = b.offset_flags >> 8;
            if (b.offset_flags & 1) {                                                   // a virtual base: how far it is stands in the table of the object, `offset` from it
                const char* table;
                memcpy(&table, at, sizeof table);
                memcpy(&offset, table + offset, sizeof offset);
            }
            at += offset;
        }
        b.type->visit(at, open && (b.offset_flags & 2), visitor);
    }
}

const void* only_part(const __class_type_info& type, const void* whole, const __class_type_info& wanted) {
    struct Search final : Visitor {
        explicit Search(const __class_type_info& wanted) : wanted(wanted) {}
        void part(const __class_type_info& type, const void* at, bool open) override {
            if (!type.same(wanted)) return;
            if (count && at == found) { public_ |= open; return; }                      // a virtual base, on another way
            ++count;
            found = at;
            public_ = open;
        }
        const __class_type_info& wanted;
        const void* found = nullptr;
        uint32_t count = 0;
        bool public_ = false;
    } search(wanted);
    type.visit(whole, true, search);
    return search.count == 1 && search.public_ ? search.found : nullptr;
}

bool __class_type_info::catches(const std::type_info& thrown, void*& object) const {
    const __class_type_info* const type = thrown.as_class();
    const void* const part = type ? only_part(*type, object, *this) : nullptr;
    if (part) object = const_cast<void*>(part);
    return part != nullptr;
}
// A pointer goes to a handler for void*, for more qualifiers, and for a public base of what it points to.
bool __pointer_type_info::catches(const std::type_info& thrown, void*& object) const {
    const std::type_info* const other = thrown.pointed_at();
    if (!other || (thrown.pointer_flags() & ~flags & 7)) return false;
    void* pointer;
    memcpy(&pointer, object, sizeof pointer);
    if (!pointee->same(*other) && strcmp(pointee->name, "v") != 0) {
        const __class_type_info *const to = pointee->as_class(), *const from = other->as_class();
        if (!to || !from || !pointer) return false;                                     // of a null pointer nobody can say where a virtual base would be
        const void* const part = only_part(*from, pointer, *to);
        if (!part) return false;
        pointer = const_cast<void*>(part);
    }
    object = pointer;
    return true;
}

// dynamic_cast<To*>(from): `sub` is the part of a larger object that is of the class `from`. Its table says where the whole begins and what it is.
extern "C" void* __dynamic_cast(const void* sub, const __class_type_info* from, const __class_type_info* to, ptrdiff_t) {
    const char* table;
    memcpy(&table, sub, sizeof table);
    ptrdiff_t top;
    const __class_type_info* type;
    memcpy(&top, table - 16, sizeof top);
    memcpy(&type, table - 8, sizeof type);
    const void* const whole = static_cast<const char*>(sub) + top;
    struct Down final : Visitor {                                                       // the parts of the wanted class that have `sub` in them
        Down(const void* sub, const __class_type_info& from, const __class_type_info& to) : sub(sub), from(from), to(to) {}
        void part(const __class_type_info& type, const void* at, bool) override {
            if (!type.same(to) || at == found || only_part(type, at, from) != sub) return;
            ++count;
            found = at;
        }
        const void* const sub;
        const __class_type_info &from, &to;
        const void* found = nullptr;
        uint32_t count = 0;
    } down(sub, *from, *to);
    type->visit(whole, true, down);
    if (down.count) return down.count == 1 ? const_cast<void*>(down.found) : nullptr;
    return only_part(*type, whole, *from) == sub ? const_cast<void*>(only_part(*type, whole, *to)) : nullptr;    // across, by way of the whole
}

}  // namespace __cxxabiv1
