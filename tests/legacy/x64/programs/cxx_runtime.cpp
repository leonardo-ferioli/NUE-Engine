// The second level of the Itanium C++ ABI's exceptions for the PlayStation 4 programs: exception objects, who takes which type, and the routine that reads the
// table of a function (.gcc_except_table). A title has all this in its C++ library, compiled like the rest of it. Written from the text of the ABI for what
// cxx.cpp does; one thread, a fixed number of exceptions at a time. Missing, and it stops there: lists of allowed types (`throw(...)`), `catch (void*)`; of two
// bases of one type the first is taken.
#include "unwinder.hpp"

namespace std {
// The compiler writes objects of the classes below for every type that is thrown or caught: a pointer to the class's table of virtual functions, the name, and
// what the class adds. The virtual functions are this file's own.
class type_info {
public:
    virtual bool is_pointer() const;
    virtual bool takes(const type_info* thrown, void*& object) const;                                     // a catch of this type; moves `object` to a base
    virtual bool finds(const type_info* base, void*& object) const;                                       // a class: `base` in an object of it
    const char* name;
};
[[noreturn]] void terminate() noexcept { put("terminate", 1); __builtin_trap(); }
}  // namespace std

namespace __cxxabiv1 {
class __fundamental_type_info : public std::type_info { public: bool is_pointer() const override; };
class __class_type_info : public std::type_info { public: bool takes(const std::type_info* thrown, void*& object) const override; };
class __si_class_type_info : public __class_type_info {                                                   // one public base, at the start
public:
    bool finds(const std::type_info* wanted, void*& object) const override;
    const __class_type_info* base;
};
struct Base { const __class_type_info* type; long offset_and_flags; };
class __vmi_class_type_info : public __class_type_info {                                                   // any other bases
public:
    bool finds(const std::type_info* wanted, void*& object) const override;
    unsigned flags, count;
    Base bases[1];
};
class __pbase_type_info : public std::type_info {
public:
    bool is_pointer() const override;
    unsigned flags;
    const std::type_info* pointee;
};
class __pointer_type_info : public __pbase_type_info { public: bool takes(const std::type_info* thrown, void*& object) const override; };
}  // namespace __cxxabiv1

bool std::type_info::is_pointer() const { return false; }
bool std::type_info::takes(const type_info* thrown, void*&) const { return thrown == this; }
bool std::type_info::finds(const type_info* base, void*&) const { return base == this; }

namespace __cxxabiv1 {

bool __fundamental_type_info::is_pointer() const { return false; }                                        // where this is, clang writes the types of int etc.
bool __pbase_type_info::is_pointer() const { return true; }
bool __class_type_info::takes(const std::type_info* thrown, void*& object) const { return !thrown->is_pointer() && thrown->finds(this, object); }

bool __si_class_type_info::finds(const std::type_info* wanted, void*& object) const { return wanted == this || base->finds(wanted, object); }
bool __vmi_class_type_info::finds(const std::type_info* wanted, void*& object) const {
    if (wanted == this) return true;
    for (unsigned i = 0; i < count; ++i) {
        const Base& b = bases[i];
        if (!(b.offset_and_flags & 2)) continue;                                                           // not public
        long offset = b.offset_and_flags >> 8;
        if (object && (b.offset_and_flags & 1))                                                          // virtual: the object says where, before its table
            memcpy(&offset, *static_cast<const char* const*>(object) + offset, 8);
        void* inside = object ? static_cast<char*>(object) + offset : nullptr;
        if (b.type->finds(wanted, inside)) { object = inside; return true; }
    }
    return false;
}
// `object` is the pointer itself. The catch may add const and volatile, and may name a base of what the pointer points to.
bool __pointer_type_info::takes(const std::type_info* thrown, void*& object) const {
    if (thrown == this) return true;
    if (!thrown->is_pointer()) return false;
    const auto* other = static_cast<const __pbase_type_info*>(thrown);
    return !(other->flags & ~flags) && other->pointee->finds(pointee, object);
}

namespace {

constexpr u64 kClass = 0x4E55455443505000;                                                                 // the language and the library of an exception: "NUETCPP"
constexpr usize kObjectBytes = 256, kObjects = 24;
struct Thrown {
    const std::type_info* type;
    void (*destroy)(void*);
    Thrown* next;                                      // the catch block that this one is inside of
    int blocks;                                        // catch blocks that have it; negative: it is on its way again
    int selector;                                      // what the first pass found
    u64 landing_pad;
    void* object;                                      // as the catch block sees it: a base, or the pointer
    _Unwind_Exception exception;                       // the object is right behind
};
struct Place { alignas(16) u8 bytes[sizeof(Thrown) + kObjectBytes]; };
Place g_places[kObjects];
bool g_used[kObjects];
Thrown* g_caught;                                      // of the innermost catch block

Thrown* thrown_of(_Unwind_Exception* e) { return reinterpret_cast<Thrown*>(reinterpret_cast<u8*>(e) - __builtin_offsetof(Thrown, exception)); }
void* object_of(Thrown* t) { return t + 1; }
static_assert(sizeof(Thrown) % 16 == 0 && __builtin_offsetof(Thrown, exception) + sizeof(_Unwind_Exception) == sizeof(Thrown));

[[noreturn]] void raise(Thrown* t) {
    _Unwind_RaiseException(&t->exception);
    std::terminate();                                  // it came back: nobody takes it
}

}  // namespace

extern "C" {

void* __cxa_allocate_exception(usize bytes) {
    for (usize i = 0; bytes <= kObjectBytes && i < kObjects; ++i)
        if (!g_used[i]) {
            g_used[i] = true;
            memset(g_places[i].bytes, 0, sizeof(Thrown));
            return g_places[i].bytes + sizeof(Thrown);
        }
    std::terminate();
}
void __cxa_free_exception(void* object) { g_used[(static_cast<u8*>(object) - g_places[0].bytes) / sizeof(Place)] = false; }

[[noreturn]] void __cxa_throw(void* object, std::type_info* type, void (*destroy)(void*)) {
    Thrown* const t = static_cast<Thrown*>(object) - 1;
    t->type = type;
    t->destroy = destroy;
    t->exception.exception_class = kClass;
    raise(t);
}
void* __cxa_get_exception_ptr(void* exception) { return thrown_of(static_cast<_Unwind_Exception*>(exception))->object; }
void* __cxa_begin_catch(void* exception) {
    Thrown* const t = thrown_of(static_cast<_Unwind_Exception*>(exception));
    t->blocks = (t->blocks < 0 ? -t->blocks : t->blocks) + 1;
    if (t != g_caught) { t->next = g_caught; g_caught = t; }
    return t->object;
}
void __cxa_end_catch() {
    Thrown* const t = g_caught;
    if (t->blocks < 0) {                               // left by `throw;`: whoever takes it next destroys it
        if (++t->blocks == 0) g_caught = t->next;
    } else if (--t->blocks == 0) {
        g_caught = t->next;
        if (t->destroy) t->destroy(object_of(t));
        __cxa_free_exception(object_of(t));
    }
}
[[noreturn]] void __cxa_rethrow() {
    if (!g_caught) std::terminate();
    g_caught->blocks = -g_caught->blocks;
    raise(g_caught);
}

// Asked about every function between the throw and the catch, twice: does it take the exception; then, does it have something to clean up.
_Unwind_Reason_Code __gxx_personality_v0(int version, int actions, u64 exception_class, _Unwind_Exception* exception, _Unwind_Context* context) {
    const u8* const data = reinterpret_cast<const u8*>(_Unwind_GetLanguageSpecificData(context));
    if (version != 1 || exception_class != kClass) return _URC_FATAL_PHASE1_ERROR;
    if (!data) return _URC_CONTINUE_UNWIND;
    Thrown* const t = thrown_of(exception);
    u64 landing_pad = 0;
    int selector = 0;
    if (actions & _UA_HANDLER_FRAME) {
        landing_pad = t->landing_pad;
        selector = t->selector;
    } else {
        const u64 begin = _Unwind_GetRegionStart(context);
        int before = 0;
        const u64 address = _Unwind_GetIPInfo(context, &before), at = address - (before ? 0 : 1) - begin;
        Tables in(data);
        const u8 pads_form = in.number<u8>();
        const u64 pads = pads_form == 0xFF ? begin : in.address(pads_form);
        const u8 types_form = in.number<u8>();
        const u8* types = nullptr;
        if (types_form != 0xFF) { const u64 distance = in.uleb(); types = in.at + distance; }
        const u8 sites_form = in.number<u8>();
        const u64 sites_bytes = in.uleb();
        const u8* const chains = in.at + sites_bytes;
        u64 chain = 0;
        for (bool found = false; !found;) {
            if (in.at >= chains) std::terminate();     // a call that must not throw
            const u64 site = in.address(sites_form), bytes = in.address(sites_form), pad = in.address(sites_form);
            chain = in.uleb();
            found = at >= site && at < site + bytes;
            landing_pad = found && pad ? pads + pad : 0;
        }
        if (!landing_pad) return _URC_CONTINUE_UNWIND;
        if (chain) {
            for (Tables link(chains + chain - 1);;) {
                const s64 number = link.sleb();
                const u8* const from = link.at;
                const s64 distance = link.sleb();
                if (number < 0) std::terminate();      // a list of allowed types
                if (number > 0) {
                    const unsigned size = (types_form & 7) == 2 ? 2 : (types_form & 7) == 3 ? 4 : 8;
                    const auto* type = reinterpret_cast<const std::type_info*>(Tables(types - static_cast<u64>(number) * size).address(types_form));
                    void* object = object_of(t);
                    if (t->type->is_pointer()) object = *static_cast<void**>(object);
                    if (!type || type->takes(t->type, object)) {
                        if (!(actions & _UA_SEARCH_PHASE)) std::terminate();                               // the first pass did not see it
                        t->landing_pad = landing_pad;
                        t->selector = static_cast<int>(number);
                        t->object = object;
                        return _URC_HANDLER_FOUND;
                    }
                } else {
                    chain = 0;                         // the end of the chain is a clean-up
                }
                if (!distance) break;
                link.at = from + distance;
            }
            if (chain) return _URC_CONTINUE_UNWIND;    // catches only, and none for this type
        }
        if (actions & _UA_SEARCH_PHASE) return _URC_CONTINUE_UNWIND;
    }
    _Unwind_SetGR(context, 0, reinterpret_cast<u64>(exception));
    _Unwind_SetGR(context, 1, static_cast<u64>(static_cast<s64>(selector)));
    _Unwind_SetIP(context, landing_pad);
    return _URC_INSTALL_CONTEXT;
}

}  // extern "C"
}  // namespace __cxxabiv1
