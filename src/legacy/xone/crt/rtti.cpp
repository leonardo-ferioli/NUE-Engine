// type_info, dynamic_cast, typeid, std::exception and exception_ptr. The compiler's structures are the ones every x64 program of Visual C++ carries: 32-bit
// addresses relative to the image, whose base comes from the structure's own address.
#include "crt/crt.hpp"
#include "nue_legacy/xone/exceptions.hpp"

#include <deque>
#include <iterator>
#include <mutex>
#include <vector>

namespace nue::legacy::xone {
namespace { ExceptionHooks g_hooks; }
void set_exception_hooks(const ExceptionHooks& hooks) { g_hooks = hooks; }
const ExceptionHooks& exception_hooks() { return g_hooks; }
}  // namespace nue::legacy::xone

namespace nue::legacy::xone::crt {
namespace {

struct TypeInfo { const uint64_t* vtable; std::atomic<char*> name; char raw[1]; };       // raw: ".?AVName@Space@@"
struct Locator { uint32_t signature, offset, constructor_offset, type, hierarchy, self; };
struct Hierarchy { uint32_t signature, attributes, count, bases; };
struct Base { uint32_t type, contained; int32_t member, table, inside; uint32_t attributes; };
constexpr uint32_t kNotVisible = 1, kAmbiguous = 2, kPrivate = 4 | 8;       // attributes of a base; 8: private or protected in the complete object

template <class T> const T* at(uint64_t image, uint32_t rva) { return reinterpret_cast<const T*>(image + rva); }
bool same(const TypeInfo* a, const TypeInfo* b) { return a == b || !std::strcmp(a->raw, b->raw); }
struct Complete { const Locator* locator; uint64_t image; uint8_t* object; };
Complete complete_object(void* p) {
    const auto* table = *static_cast<const uint64_t* const*>(p);
    const auto* l = reinterpret_cast<const Locator*>(table[-1]);
    auto* object = static_cast<uint8_t*>(p) - l->offset;
    if (l->constructor_offset) { int32_t d; std::memcpy(&d, static_cast<uint8_t*>(p) - l->constructor_offset, 4); object -= d; }
    return {l, reinterpret_cast<uint64_t>(l) - l->self, object};
}
uint8_t* base_at(uint8_t* object, const Base& b) {
    uint8_t* p = object + b.member;
    if (b.table >= 0) {
        const uint8_t* offsets;
        std::memcpy(&offsets, object + b.table, 8);
        int32_t d;
        std::memcpy(&d, offsets + b.inside, 4);
        p += b.table + d;
    }
    return p;
}

// dynamic_cast: down (or up) from the object `p` is part of, else across through the complete object, as the language says.
// `delta`: a class whose only table of functions is a virtual base's is given by that base, this far from it.
void* dynamic_cast_(void* p, int32_t delta, const TypeInfo* from, const TypeInfo* to, int32_t reference) {
    if (!p) return nullptr;
    const Complete whole = complete_object(p);
    p = static_cast<uint8_t*>(p) - delta;
    const Hierarchy& h = *at<Hierarchy>(whole.image, whole.locator->hierarchy);
    const auto* bases = at<uint32_t>(whole.image, h.bases);
    const auto base = [&](uint32_t i) -> const Base& { return *at<Base>(whole.image, bases[i]); };
    const auto type = [&](uint32_t i) { return at<TypeInfo>(whole.image, base(i).type); };
    // A target that contains the part `p` points to, publicly.
    uint8_t* found = nullptr;
    bool several = false;
    for (uint32_t i = 0; i < h.count; ++i) {
        if (!same(type(i), to)) continue;
        uint8_t* target = base_at(whole.object, base(i));
        for (uint32_t k = i + 1; k <= i + base(i).contained && k < h.count; ++k) {
            if (!same(type(k), from) || base_at(whole.object, base(k)) != p || (base(k).attributes & kNotVisible)) continue;
            if (found && found != target) several = true;
            found = target;
            break;
        }
    }
    if (found && !several) return found;
    // Across: `p` is a public part of the complete object, which has one public target.
    if (!found) {
        bool visible = false;
        for (uint32_t i = 0; i < h.count && !visible; ++i) visible = same(type(i), from) && base_at(whole.object, base(i)) == p && !(base(i).attributes & (kNotVisible | kPrivate));
        if (visible) for (uint32_t i = 0; i < h.count; ++i) {
            if (!same(type(i), to) || (base(i).attributes & (kNotVisible | kPrivate | kAmbiguous))) continue;
            uint8_t* target = base_at(whole.object, base(i));
            if (found && found != target) several = true;
            found = target;
        }
        if (found && !several) return found;
    }
    if (reference) fatal("xone: a dynamic_cast to a reference failed (%s to %s); the title would receive std::bad_cast", from->raw, to->raw);
    return nullptr;
}
const TypeInfo* typeid_(void* p) {
    if (!p) fatal("xone: typeid of a null pointer; the title would receive std::bad_typeid");
    const Complete whole = complete_object(p);
    return at<TypeInfo>(whole.image, whole.locator->type);
}

// ".?AVInner@Outer@@" -> "class Outer::Inner"; names with templates or other things stay as they are.
std::string readable(const char* raw) {
    std::string s(raw);
    const char* kind = s.starts_with(".?AV") ? "class " : s.starts_with(".?AU") ? "struct " : s.starts_with(".?AT") ? "union " : s.starts_with(".?AW4") ? "enum " : nullptr;
    if (!kind) {
        static constexpr struct { const char *raw, *name; } kPlain[] = {{".H", "int"}, {".I", "unsigned int"}, {".M", "float"}, {".N", "double"}, {".D", "char"}, {".E", "unsigned char"}, {".C", "signed char"}, {".F", "short"},
            {".G", "unsigned short"}, {".J", "long"}, {".K", "unsigned long"}, {"._J", "__int64"}, {"._K", "unsigned __int64"}, {"._N", "bool"}, {"._W", "wchar_t"}, {".X", "void"}};
        for (const auto& k : kPlain) if (s == k.raw) return k.name;
        return s;
    }
    if (!s.ends_with("@@") || s.find('?', 2) != std::string::npos || s.find('$') != std::string::npos) return s;
    size_t at = s[3] == 'W' ? 5 : 4;
    std::string name;
    std::vector<std::string> seen;
    while (at < s.size() && s[at] != '@') {
        std::string part;
        if (s[at] >= '0' && s[at] <= '9') { const size_t i = size_t(s[at] - '0'); if (i >= seen.size()) return s; part = seen[i]; ++at; }
        else { const size_t end = s.find('@', at); part = s.substr(at, end - at); seen.push_back(part); at = end + 1; }
        name = name.empty() ? part : part + "::" + name;
    }
    return kind + name;
}
const char* type_name(TypeInfo* t, void*) {
    if (const char* n = t->name.load(std::memory_order_acquire)) return n;
    const std::string text = readable(t->raw);
    auto* mine = static_cast<char*>(allocate(text.size() + 1));
    std::memcpy(mine, text.c_str(), text.size() + 1);
    char* other = nullptr;
    if (!t->name.compare_exchange_strong(other, mine)) { release(mine); return other; }
    return mine;
}
void type_destroy(TypeInfo* t) { release(t->name.exchange(nullptr)); }
bool type_equal(const TypeInfo* a, const TypeInfo* b) { return !std::strcmp(a->raw + 1, b->raw + 1); }
bool type_different(const TypeInfo* a, const TypeInfo* b) { return !type_equal(a, b); }
bool type_before(const TypeInfo* a, const TypeInfo* b) { return std::strcmp(a->raw + 1, b->raw + 1) <= 0 && !type_equal(a, b); }

// ---------------------------------------------------------------------------------------------------- std::exception
struct Exception { const uint64_t* vtable; const char* what; bool owned; };
const char* exception_what(const Exception* e) { return e->what ? e->what : "Unknown exception"; }
void exception_destroy(Exception* e) { if (e->owned) release(const_cast<char*>(e->what)); e->what = nullptr; e->owned = false; }
Exception* exception_delete(Exception* e, uint32_t flags) { exception_destroy(e); if (flags & 1) release(e); return e; }

// A class of the library with its virtual functions and what typeid reads before them.
struct HostClass {
    struct alignas(16) { uint64_t vtable; uint64_t name; char raw[48]; } types[2];
    Locator locator; Hierarchy hierarchy; uint32_t list[2]; Base bases[2];
    struct { uint64_t locator, functions[2]; } table;
    HostClass(const char* own, const char* base) {
        const auto rva = [this](const void* p) { return uint32_t(reinterpret_cast<uint64_t>(p) - reinterpret_cast<uint64_t>(this)); };
        std::memset(static_cast<void*>(this), 0, sizeof *this);
        std::memcpy(types[0].raw, own, std::strlen(own) + 1);
        const uint32_t count = base ? 2 : 1;
        if (base) std::memcpy(types[1].raw, base, std::strlen(base) + 1);
        locator = {1, 0, 0, rva(&types[0]), rva(&hierarchy), rva(&locator)};
        hierarchy = {0, 0, count, rva(list)};
        for (uint32_t i = 0; i < count; ++i) { list[i] = rva(&bases[i]); bases[i] = {rva(&types[i]), count - 1 - i, 0, -1, 0, 0}; }
        table = {reinterpret_cast<uint64_t>(&locator), {host<&exception_delete>("std::exception::~exception"), host<&exception_what>("std::exception::what")}};
    }
    const uint64_t* functions() const { return table.functions; }
};
#define HOST_CLASS(function, own, base) const uint64_t* function() { static const auto* k = new HostClass(own, base); return k->functions(); }
HOST_CLASS(exception_table, ".?AVexception@std@@", nullptr)
HOST_CLASS(bad_cast_table, ".?AVbad_cast@std@@", ".?AVexception@std@@")
HOST_CLASS(invalid_operation_table, ".?AVinvalid_operation@Concurrency@@", ".?AVexception@std@@")
HOST_CLASS(task_canceled_table, ".?AVtask_canceled@Concurrency@@", ".?AVexception@std@@")

Exception* construct(Exception* e, const uint64_t* table, const char* text) {
    e->vtable = table; e->what = nullptr; e->owned = false;
    if (text) {
        const size_t n = std::strlen(text) + 1;
        auto* copy = static_cast<char*>(allocate(n));
        if (copy) std::memcpy(copy, text, n);
        e->what = copy;
        e->owned = copy != nullptr;
    }
    return e;
}
Exception* copy(Exception* e, const uint64_t* table, const Exception* from) {
    if (from->owned) return construct(e, table, from->what);
    e->vtable = table; e->what = from->what; e->owned = false;
    return e;
}
Exception* exception_new(Exception* e) { return construct(e, exception_table(), nullptr); }
Exception* exception_text(Exception* e, const char* const* text) { return construct(e, exception_table(), *text); }
Exception* exception_static(Exception* e, const char* const* text, int32_t) { e->vtable = exception_table(); e->what = *text; e->owned = false; return e; }
Exception* exception_copy(Exception* e, const Exception* from) { return copy(e, exception_table(), from); }
Exception* bad_cast_text(Exception* e, const char* text) { return construct(e, bad_cast_table(), text); }
Exception* bad_cast_copy(Exception* e, const Exception* from) { return copy(e, bad_cast_table(), from); }
Exception* invalid_operation_text(Exception* e, const char* text) { return construct(e, invalid_operation_table(), text); }
Exception* task_canceled_new(Exception* e) { return construct(e, task_canceled_table(), nullptr); }

// ---------------------------------------------------------------------------------------------------- throwing, exception_ptr
void cxx_throw(X64Context& c, uint64_t object, uint64_t info) {
    if (!exception_hooks().throw_cxx) fatal("xone: the title threw a C++ exception and the host program gave no way to do it (set_exception_hooks)");
    exception_hooks().throw_cxx(c, object, info);
}
void handler_called(X64Context&) { fatal("xone: a language handler was called as a function; the host program's exceptions read its tables instead"); }

struct ThrowInfo { uint32_t attributes, destructor, forward, types; };
struct Catchable { uint32_t properties, type; int32_t member, table, inside; uint32_t size, copy; };
struct Kept { std::atomic<int32_t> references{1}; CaughtException what{}; uint32_t size = 0; };          // object: a copy of its own
struct ExceptionPtr { Kept* kept; uint64_t unused; };

const Catchable* own_type(const CaughtException& e) {
    const auto* info = reinterpret_cast<const ThrowInfo*>(e.throw_info);
    const auto* list = info ? at<uint32_t>(e.image, info->types) : nullptr;
    return list && list[0] ? at<Catchable>(e.image, list[1]) : nullptr;
}
void* copy_object(X64Context& c, const CaughtException& e, const void* from) {
    const Catchable* t = own_type(e);
    if (!t) return nullptr;
    void* to = allocate(t->size);
    if (t->copy) {
        if (t->properties & 4) call_guest<void>(c, e.image + t->copy, to, from, int32_t(1));             // has virtual bases
        else call_guest<void>(c, e.image + t->copy, to, from);
    } else std::memcpy(to, from, t->size);
    if (t->properties & 8) { void* handle; std::memcpy(&handle, to, 8); if (handle) call_guest<uint32_t>(c, (*static_cast<uint64_t**>(handle))[1], handle); }     // a WinRT handle: AddRef
    return to;
}
void destroy_kept(X64Context& c, Kept* k) {
    const auto* info = reinterpret_cast<const ThrowInfo*>(k->what.throw_info);
    if (k->what.object && info && info->destructor) call_guest<void>(c, k->what.image + info->destructor, k->what.object);
    release(reinterpret_cast<void*>(k->what.object));
    delete k;
}
void pointer_create(ExceptionPtr* p) { *p = {}; }
void pointer_copy(ExceptionPtr* p, const ExceptionPtr* from) { *p = *from; if (p->kept) p->kept->references.fetch_add(1, std::memory_order_relaxed); }
void pointer_destroy(X64Context& c, ExceptionPtr* p) { if (Kept* k = std::exchange(p->kept, nullptr)) if (k->references.fetch_sub(1, std::memory_order_acq_rel) == 1) destroy_kept(c, k); }
void pointer_current(X64Context& c, ExceptionPtr* p) {
    pointer_destroy(c, p);
    CaughtException e{};
    if (!exception_hooks().current || !exception_hooks().current(c, &e) || !e.object) return;
    auto* k = new Kept;
    k->what = e;
    k->what.object = reinterpret_cast<uint64_t>(copy_object(c, e, reinterpret_cast<const void*>(e.object)));
    p->kept = k;
}
void pointer_rethrow(X64Context& c, const ExceptionPtr* p) {
    if (!p->kept) fatal("xone: the title threw an empty exception_ptr; it would receive std::bad_exception");
    // The catch block destroys what is thrown but does not free it: it was never on the heap in the original. The last ones of each thread are kept, and are
    // freed when others take their place.
    thread_local std::deque<void*> thrown;
    void* object = copy_object(c, p->kept->what, reinterpret_cast<const void*>(p->kept->what.object));
    thrown.push_back(object);
    if (thrown.size() > 32) { release(thrown.front()); thrown.pop_front(); }
    cxx_throw(c, reinterpret_cast<uint64_t>(object), p->kept->what.throw_info);
}

#define E1(name, function) NUE_CRT_AS(name, function, Done, "")
const Export kExports[] = {
    NUE_CRT_AS("__RTDynamicCast", dynamic_cast_, Done, "a failed cast to a reference stops the program: the title's std::bad_cast is not the library's to throw"), E1("__RTtypeid", typeid_),
    NUE_CRT_AS("?_name_internal_method@type_info@@QEBAPEBDPEAU__type_info_node@@@Z", type_name, Done, "names with templates are not undecorated"),
    E1("?_type_info_dtor_internal_method@type_info@@QEAAXXZ", type_destroy), E1("??8type_info@@QEBA_NAEBV0@@Z", type_equal), E1("??9type_info@@QEBA_NAEBV0@@Z", type_different), E1("?before@type_info@@QEBA_NAEBV1@@Z", type_before),
    E1("??0exception@std@@QEAA@XZ", exception_new), E1("??0exception@std@@QEAA@AEBQEBD@Z", exception_text), E1("??0exception@std@@QEAA@AEBQEBDH@Z", exception_static), E1("??0exception@std@@QEAA@AEBV01@@Z", exception_copy),
    E1("??1exception@std@@UEAA@XZ", exception_destroy), E1("?what@exception@std@@UEBAPEBDXZ", exception_what), E1("??0bad_cast@std@@QEAA@PEBD@Z", bad_cast_text), E1("??0bad_cast@std@@QEAA@AEBV01@@Z", bad_cast_copy),
    E1("??1bad_cast@std@@UEAA@XZ", exception_destroy), E1("??0invalid_operation@Concurrency@@QEAA@PEBD@Z", invalid_operation_text), E1("??0task_canceled@Concurrency@@QEAA@XZ", task_canceled_new),
    NUE_CRT_AS("_CxxThrowException", cxx_throw, Done, "through the host program (set_exception_hooks)"),
    NUE_CRT_AS("__CxxFrameHandler3", handler_called, Accepted, "never called: the host program's exceptions read its tables"), NUE_CRT_AS("__C_specific_handler", handler_called, Accepted, "never called: the host program's exceptions read its tables"),
    E1("?__ExceptionPtrCreate@@YAXPEAX@Z", pointer_create), E1("?__ExceptionPtrCopy@@YAXPEAXPEBX@Z", pointer_copy), E1("?__ExceptionPtrDestroy@@YAXPEAX@Z", pointer_destroy),
    NUE_CRT_AS("?__ExceptionPtrCurrentException@@YAXPEAX@Z", pointer_current, Done, "through the host program (set_exception_hooks)"), NUE_CRT_AS("?__ExceptionPtrRethrow@@YAXPEBX@Z", pointer_rethrow, Done, "through the host program (set_exception_hooks)"),
};
}  // namespace
void add_rtti() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
