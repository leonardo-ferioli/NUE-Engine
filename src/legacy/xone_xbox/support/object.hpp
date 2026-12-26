// What the console's classes share.
//
// Their interfaces are known by what titles do with them: the places they call, with what, and the identifiers that their code carries. A default interface that a
// title only gets from a method has no identifier there; kIidNotKnown stands for it, so nobody finds the object by a wrong one, and a question about an identifier
// that is not known is written in the log.
#pragma once
#include "nue_legacy/xone/winrt.hpp"
#include "nue_legacy/xone/winrt_async.hpp"
#include "nue_legacy/xone/winrt_collections.hpp"
#include "nue_legacy/xone/winrt_events.hpp"
#include "nue_legacy/xone/winrt_partial.hpp"

namespace nue::legacy::xone::xbox {

inline constexpr Guid kIidNotKnown{0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 1}};
void report_question(const char* class_name, const Guid& iid);                                  // once per class and identifier

// How the console answers what needs a service: as one that has no connection (ERROR_NETWORK_UNREACHABLE).
inline constexpr HResult kNoConnection = int32_t(0x800704CF);

template <class Self, class... I> class XboxObject : public RuntimeObject<Self, I...> {
public:
    using Base = RuntimeObject<Self, I...>;
    void* query(const Guid& iid) {
        void* found = Base::query(iid);
        if (!found) report_question(Self::kName, iid);
        return found;
    }
    HResult GetIids(uint32_t* count, Guid** out) {                                              // without those that are not known
        Guid known[sizeof...(I)];
        uint32_t n = 0;
        for (const Guid& g : Self::kIids) if (g != kIidNotKnown) known[n++] = g;
        return give_iids(known, n, count, out);
    }
};

// A class with only static members and constructors, made when somebody first asks for it.
template <class F> HResult factory(X64Context&, const Guid& iid, void** out) { static F* f = make<F>(); return f->QueryInterface(&iid, out); }
template <class F> void add_class() { add_runtime_class(F::kName, &factory<F>); }

inline HResult give_text(std::string_view s, HString* out) { if (!out) return E_Pointer; *out = make_string(s); return S_Ok; }
inline HResult give(void* object, void** out) { if (!out) return E_Pointer; *out = object; return S_Ok; }          // the reference passes to the title
template <class T> HResult give_value(T value, T* out) { if (!out) return E_Pointer; *out = value; return S_Ok; }

// An operation that ends later, on another thread, as the console's do: the title sets its handler in between.
HResult fail_later(AsyncKind kind, HResult code, void** out);

}  // namespace nue::legacy::xone::xbox
