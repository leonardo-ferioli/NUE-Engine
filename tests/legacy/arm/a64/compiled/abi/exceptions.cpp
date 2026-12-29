// What the compiler calls for `throw` and `catch`, and the function that the unwinder asks at every frame. Written for the tests of the recompiler after the Itanium C++ ABI and
// the tables that a compiler writes (.gcc_except_table); the walk through the frames and the jump to the handler are libunwind's (third_party/libunwind). No limits of a real
// library are kept: when the end of the stack is reached or something is wrong, the program is over.
#include "type_info.hpp"
#include <stdlib.h>
#include <string.h>
#include <unwind.h>

namespace std { [[noreturn]] void terminate() noexcept { abort(); } }

namespace __cxxabiv1 {
namespace {

constexpr uint64_t kClass = 0x4E55455465737400;                                         // which language an exception is of: this one, "NUETest"

struct alignas(16) Thrown {                                                             // in front of the object that was thrown
    std::type_info* type;
    void (*destroy)(void*);
    Thrown* next;                                                                       // the one that was being handled when this one was caught
    int32_t handlers;                                                                   // that handle it now. Less than 0: it was thrown again
    int32_t filter;                                                                     // what the search has found out, for the second walk
    void* object;                                                                       // the part that the handler sees
    uintptr_t landing;
    _Unwind_Exception unwind;
};
struct Globals { Thrown* caught; uint32_t uncaught; };
thread_local Globals t_globals;

Thrown* of(_Unwind_Exception* e) { return reinterpret_cast<Thrown*>(reinterpret_cast<char*>(e) - offsetof(Thrown, unwind)); }
void destroy(Thrown* t) {
    if (t->destroy) t->destroy(t + 1);
    free(t);
}

// ---- the tables
uint64_t unsigned_number(const uint8_t*& p) {
    uint64_t v = 0;
    uint32_t at = 0;
    uint8_t b;
    do { b = *p++; v |= uint64_t(b & 0x7F) << at; at += 7; } while (b & 0x80);
    return v;
}
int64_t signed_number(const uint8_t*& p) {
    uint64_t v = 0;
    uint32_t at = 0;
    uint8_t b;
    do { b = *p++; v |= uint64_t(b & 0x7F) << at; at += 7; } while (b & 0x80);
    if ((b & 0x40) && at < 64) v |= ~uint64_t(0) << at;
    return int64_t(v);
}
template <class T> T take(const uint8_t*& p) { T v; memcpy(&v, p, sizeof v); p += sizeof v; return v; }
uint64_t encoded(const uint8_t*& p, uint8_t how) {
    const uint8_t* const here = p;
    uint64_t v;
    switch (how & 15) {
        case 0: v = take<uint64_t>(p); break;
        case 1: v = unsigned_number(p); break;
        case 2: v = take<uint16_t>(p); break;
        case 3: v = take<uint32_t>(p); break;
        case 4: v = take<uint64_t>(p); break;
        case 9: v = uint64_t(signed_number(p)); break;
        case 10: v = uint64_t(int64_t(take<int16_t>(p))); break;
        case 11: v = uint64_t(int64_t(take<int32_t>(p))); break;
        case 12: v = take<uint64_t>(p); break;
        default: abort();
    }
    if (!v) return 0;
    if ((how & 0x70) == 0x10) v += uint64_t(here);                                      // from where it stands
    else if (how & 0x70) abort();
    if (how & 0x80) memcpy(&v, reinterpret_cast<const void*>(v), 8);                    // what is there is the address
    return v;
}
uint32_t bytes_of(uint8_t how) {
    switch (how & 7) {
        case 0: case 4: return 8;
        case 2: return 2;
        case 3: return 4;
        default: abort();
    }
}

struct Found { bool handler = false, cleanup = false; int32_t filter = 0; uintptr_t landing = 0; void* object = nullptr; };
Found look(const uint8_t* p, uintptr_t start, uintptr_t ip, const Thrown* thrown) {
    Found r;
    const uint8_t base_how = *p++;
    const uintptr_t base = base_how == 0xFF ? start : encoded(p, base_how);
    const uint8_t types_how = *p++;
    const uint8_t* types = nullptr;
    if (types_how != 0xFF) { const uint64_t n = unsigned_number(p); types = p + n; }
    const uint8_t calls_how = *p++;
    const uint64_t size = unsigned_number(p);
    const uint8_t* const actions = p + size;
    while (p < actions) {
        const uint64_t from = encoded(p, calls_how), count = encoded(p, calls_how), landing = encoded(p, calls_how), action = unsigned_number(p);
        if (ip < start + from) break;
        if (ip >= start + from + count) continue;
        if (!landing) return r;
        r.landing = base + landing;
        if (!action) { r.cleanup = true; return r; }
        for (const uint8_t* a = actions + action - 1;;) {
            const int64_t filter = signed_number(a);
            const uint8_t* const next = a;
            const int64_t offset = signed_number(a);
            if (!filter) r.cleanup = true;
            if (filter < 0) abort();                                                    // throw(...) at a function: gone since C++17
            if (filter > 0) {
                const uint8_t* at = types - uint64_t(filter) * bytes_of(types_how);
                const auto* const wanted = reinterpret_cast<const std::type_info*>(encoded(at, types_how));
                void* object = const_cast<Thrown*>(thrown + 1);
                if (!wanted || wanted->catches(*thrown->type, object)) {                // none: catch (...)
                    r.handler = true;
                    r.filter = int32_t(filter);
                    r.object = object;
                    return r;
                }
            }
            if (!offset) return r;
            a = next + offset;
        }
    }
    std::terminate();                                                                   // a call that may throw nothing
}

}  // namespace

extern "C" {

_Unwind_Reason_Code __gxx_personality_v0(int, _Unwind_Action actions, uint64_t language, _Unwind_Exception* e, _Unwind_Context* context) {
    const auto* const table = reinterpret_cast<const uint8_t*>(_Unwind_GetLanguageSpecificData(context));
    if (!table) return _URC_CONTINUE_UNWIND;
    if (language != kClass) abort();
    Thrown* const thrown = of(e);
    int32_t filter;
    uintptr_t landing;
    if (actions & _UA_HANDLER_FRAME) {
        filter = thrown->filter, landing = thrown->landing;
    } else {
        const Found f = look(table, _Unwind_GetRegionStart(context), _Unwind_GetIP(context) - 1, thrown);
        if (actions & _UA_SEARCH_PHASE) {
            if (!f.handler) return _URC_CONTINUE_UNWIND;
            thrown->filter = f.filter, thrown->landing = f.landing, thrown->object = f.object;
            return _URC_HANDLER_FOUND;
        }
        if (!f.landing) return _URC_CONTINUE_UNWIND;
        if (f.handler) abort();                                                         // the search would have stopped here
        if (!f.cleanup) return _URC_CONTINUE_UNWIND;
        filter = 0, landing = f.landing;
    }
    _Unwind_SetGR(context, __builtin_eh_return_data_regno(0), uintptr_t(e));
    _Unwind_SetGR(context, __builtin_eh_return_data_regno(1), uintptr_t(filter));
    _Unwind_SetIP(context, landing);
    return _URC_INSTALL_CONTEXT;
}

void* __cxa_allocate_exception(size_t size) {
    auto* const t = static_cast<Thrown*>(malloc(sizeof(Thrown) + size));
    memset(static_cast<void*>(t), 0, sizeof *t);
    return t + 1;
}
void __cxa_free_exception(void* object) { free(static_cast<Thrown*>(object) - 1); }

[[noreturn]] void __cxa_throw(void* object, std::type_info* type, void (*destroy)(void*)) {
    Thrown* const t = static_cast<Thrown*>(object) - 1;
    t->type = type;
    t->destroy = destroy;
    t->unwind.exception_class = kClass;
    ++t_globals.uncaught;
    _Unwind_RaiseException(&t->unwind);
    std::terminate();                                                                   // it comes back only when nobody catches it
}
void* __cxa_get_exception_ptr(void* e) noexcept { return of(static_cast<_Unwind_Exception*>(e))->object; }
void* __cxa_begin_catch(void* e) noexcept {
    Thrown* const t = of(static_cast<_Unwind_Exception*>(e));
    Globals& g = t_globals;
    t->handlers = (t->handlers < 0 ? -t->handlers : t->handlers) + 1;
    if (g.caught != t) t->next = g.caught, g.caught = t;
    --g.uncaught;
    return t->object;
}
void __cxa_end_catch() {
    Globals& g = t_globals;
    Thrown* const t = g.caught;
    if (!t) abort();
    if (t->handlers < 0) {                                                              // thrown again: it belongs to the next handler
        if (++t->handlers == 0) g.caught = t->next;
        return;
    }
    if (--t->handlers) return;
    g.caught = t->next;
    destroy(t);
}
[[noreturn]] void __cxa_rethrow() {
    Globals& g = t_globals;
    Thrown* const t = g.caught;
    if (!t) std::terminate();
    t->handlers = -t->handlers;
    ++g.uncaught;
    _Unwind_RaiseException(&t->unwind);
    std::terminate();
}

}  // extern "C"
}  // namespace __cxxabiv1
