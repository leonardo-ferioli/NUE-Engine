// What a title does with the console's classes, for the tests: through their tables of functions and with delegates of its own.
#pragma once
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/system.hpp"
#include "nue_legacy/xone/winrt.hpp"
#include "nue_legacy/xone/winrt_async.hpp"
#include "nue_legacy/xone/winrt_buffer.hpp"
#include "nue_legacy/xone/winrt_collections.hpp"
#include "nue_legacy/xone_xbox/xbox.hpp"
#include "nue_test.h"
#include "test_env.h"

#include <atomic>
#include <functional>
#include <thread>

namespace title {
using namespace nue::legacy::xone;

struct IHandler;
class Handler final : public Object<Handler, Interface<IHandler>> {                             // any delegate: Invoke with what it gets
public:
    static constexpr Guid kIids[] = {{1, 0, 0, {1}}};
    using Function = std::function<HResult(X64Context&, void*, void*)>;
    explicit Handler(Function f) : f_(std::move(f)) { vtable = vtable_named<Interface<IHandler>, NUE_XONE_IUNKNOWN(Handler), &Handler::Invoke>("a title's delegate"); }
    HResult Invoke(X64Context& c, void* a, void* b) { return f_(c, a, b); }
private:
    Function f_;
};
inline GuestRef handler(Handler::Function f) { return GuestRef::take(make<Handler>(std::move(f))->guest()); }

template <class... A> HResult method(X64Context& c, void* object, unsigned slot, A... a) { return call_method<HResult>(c, object, slot, a...); }
template <class T, class... A> T value(X64Context& c, void* object, unsigned slot, A... a) { T v{}; CHECK(call_method<HResult>(c, object, slot, a..., &v) == S_Ok); return v; }
template <class... A> GuestRef object(X64Context& c, void* from, unsigned slot, A... a) { return GuestRef::take(value<void*>(c, from, slot, a...)); }
inline GuestRef factory(X64Context& c, const char16_t* name, const Guid& iid) { void* f = nullptr; CHECK(get_activation_factory(c, name, iid, &f) == S_Ok); return GuestRef::take(f); }
inline std::string string(X64Context& c, void* object, unsigned slot) { const HString s = value<HString>(c, object, slot); const std::string t = text_of(s); drop_string(s); return t; }
inline GuestRef as(X64Context& c, void* object, const Guid& iid) { void* p = nullptr; CHECK(query_interface(c, object, iid, &p) == S_Ok); return GuestRef::take(p); }

inline bool same(const std::string& seen, const std::string& expected) { if (seen != expected) std::printf("  seen     %s\n  expected %s\n", seen.c_str(), expected.c_str()); return seen == expected; }
struct Text {                                                                                   // an argument that is a string
    HString s;
    Text(const char* t) : s(make_string(std::string_view(t))) {}
    ~Text() { drop_string(s); }
    operator HString() const { return s; }
};

inline bool wait_for(const std::function<bool()>& done) {
    for (int i = 0; i < 10000 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return done();
}
// The end of an operation, by its handler: what it says its state is (1: done, 3: failed).
inline int finish(X64Context& c, void* operation) {
    auto state = std::make_shared<std::atomic<int>>(-1);
    const GuestRef h = handler([state, operation](X64Context&, void* o, void* s) { CHECK(o == operation); *state = int(reinterpret_cast<uintptr_t>(s) & 0xFFFFFFFF); return S_Ok; });
    CHECK(method(c, operation, 6, h.get()) == S_Ok);
    CHECK(wait_for([&] { return *state >= 0; }));
    return *state;
}
}  // namespace title
