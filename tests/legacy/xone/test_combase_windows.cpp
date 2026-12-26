// combase of the layer against this Windows' own.
#include "dll.hpp"
#include "nue_legacy/xone/combase.hpp"
using namespace both;

template <class S> void strings(Log& log) {
    using H = void*;
    H a = nullptr, b = nullptr, c = nullptr, r = nullptr;
    uint64_t header[3] = {};
    const char16_t* text = u"hello world";
    log("create %x", S::template call<int>("WindowsCreateString", text, 5u, &a)); log("empty %x %d", S::template call<int>("WindowsCreateString", text, 0u, &b), 0); log("null %d", b == nullptr);
    log("no text %x", S::template call<int>("WindowsCreateString", uint64_t(0), 3u, &b)); log("no out %x", S::template call<int>("WindowsCreateString", text, 3u, uint64_t(0)));
    log("reference %x", S::template call<int>("WindowsCreateStringReference", text, 11u, static_cast<uint64_t*>(header), &r)); log("same %d", r == static_cast<void*>(header));
    log("not ended %x", S::template call<int>("WindowsCreateStringReference", text, 5u, static_cast<uint64_t*>(header) , &c)); log("null %d", c == nullptr);
    S::template call<int>("WindowsCreateStringReference", text, 11u, static_cast<uint64_t*>(header), &r);
    log("lengths %u %u %u", S::template call<uint32_t>("WindowsGetStringLen", a), S::template call<uint32_t>("WindowsGetStringLen", r), S::template call<uint32_t>("WindowsGetStringLen", H(nullptr)));
    uint32_t n = 99;
    const char16_t* p = S::template call<const char16_t*>("WindowsGetStringRawBuffer", a, &n);
    log("buffer %s %u own %d", layer::utf8(p).c_str(), n, p != text);
    p = S::template call<const char16_t*>("WindowsGetStringRawBuffer", r, &n);
    log("buffer %s %u own %d", layer::utf8(p).c_str(), n, p != text);
    p = S::template call<const char16_t*>("WindowsGetStringRawBuffer", H(nullptr), &n);
    log("buffer '%s' %u", layer::utf8(p).c_str(), n);
    H d = nullptr, e = nullptr;
    log("duplicate %x", S::template call<int>("WindowsDuplicateString", a, &d)); log("same %d", d == a); log("duplicate reference %x", S::template call<int>("WindowsDuplicateString", r, &e)); log("same %d", e == r);
    int order = 99;
    for (H x : {a, r, H(nullptr)}) for (H y : {a, e, H(nullptr)}) { S::template call<int>("WindowsCompareStringOrdinal", x, y, &order); log("order %d", order); }
    log("empty %d %d", S::template call<int>("WindowsIsStringEmpty", a), S::template call<int>("WindowsIsStringEmpty", H(nullptr)));
    H j = nullptr;
    log("join %x", S::template call<int>("WindowsConcatString", a, r, &j)); log("%s", layer::utf8(S::template call<const char16_t*>("WindowsGetStringRawBuffer", j, uint64_t(0))).c_str());
    for (H x : {a, d, e, j, r, H(nullptr)}) log("delete %x", S::template call<int>("WindowsDeleteString", x));
}

// An object as a title has them, for each side.
struct Thing;
static constexpr Guid kThing{0x12345678, 1, 2, {1, 2, 3, 4, 5, 6, 7, 8}};
static int g_references = 1;
static int32_t thing_query(Thing* t, const Guid* iid, void** out) { if (*iid == kIidUnknown || *iid == kThing) { *out = t; ++g_references; return 0; } *out = nullptr; return E_NoInterface; }
static uint32_t thing_add(Thing*) { return uint32_t(++g_references); }
static uint32_t thing_release(Thing*) { return uint32_t(--g_references); }
struct Thing { const uint64_t* table; };
template <class S> Thing* thing() {
    static const uint64_t table[] = {S::template callback<&thing_query>(), S::template callback<&thing_add>(), S::template callback<&thing_release>()};
    static Thing t{table};
    g_references = 1;
    return &t;
}
template <class S, class R, class... A> R method(void* object, unsigned slot, A... a) {
    const uint64_t f = (*static_cast<uint64_t**>(object))[slot];
    if constexpr (std::is_same_v<S, Ours>) return call_guest<R>(current(), f, object, a...); else return reinterpret_cast<R (*)(void*, A...)>(f)(object, a...);
}
static int32_t in_context(int* data) { return *data += 5; }

template <class S> void objects(Log& log) {
    S::template call<int>("CoInitializeEx", uint64_t(0), 0u);
    int type = -1, qualifier = -1;
    log("again %x", S::template call<int>("CoInitializeEx", uint64_t(0), 0u)); log("apartment %x", S::template call<int>("CoGetApartmentType", &type, &qualifier)); log("%d %d", type, qualifier);
    uint64_t token = 0, token2 = 0;
    log("token %x", S::template call<int>("CoGetContextToken", &token)); S::template call<int>("CoGetContextToken", &token2); log("%d %d", token != 0, token == token2);
    constexpr Guid callback{0x000001DA, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, marshal{3, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    void* o = nullptr;
    log("context %x", S::template call<int>("CoGetObjectContext", &callback, &o));
    int data = 10;
    log("callback %d", method<S, int>(o, 3, S::template callback<&in_context>(), &data, &callback, 3, static_cast<void*>(nullptr))); log("data %d", data);
    method<S, uint32_t>(o, 2);
    log("nothing %x", S::template call<int>("CoGetObjectContext", &kThing, &o));

    void *m = nullptr, *i = nullptr;
    Thing* t = thing<S>();
    log("marshaler %x", S::template call<int>("CoCreateFreeThreadedMarshaler", t, &m)); log("references %d", g_references);
    log("IMarshal %x", method<S, int>(m, 0, &marshal, &i)); log("references %d", g_references); log("through %x", method<S, int>(i, 0, &kThing, &o)); log("same %d", o == t); method<S, uint32_t>(i, 2); log("references %d", g_references);
    method<S, uint32_t>(o, 2); method<S, uint32_t>(m, 2); log("references %d", g_references);

    void* stream = nullptr;
    log("carry %x", S::template call<int>("CoMarshalInterThreadInterfaceInStream", &kIidUnknown, t, &stream)); log("stream %d", stream != nullptr);
    o = nullptr;
    log("get %x", S::template call<int>("CoGetInterfaceAndReleaseStream", stream, &kIidUnknown, &o)); log("same %d", o == t); if (o) method<S, uint32_t>(o, 2);

    log("memory stream %x", S::template call<int>("CreateStreamOnHGlobal", uint64_t(0), 1, &stream));
    uint32_t n = 0; uint64_t at = 0; char out[16] = "............";
    log("write %x", method<S, int>(stream, 4, "abcdef", 6u, &n)); log("%u", n); log("seek %x", method<S, int>(stream, 5, int64_t(-4), 1u, &at)); log("%d", int(at));
    log("read %x", method<S, int>(stream, 3, static_cast<char*>(out), 10u, &n)); log("%u %.8s", n, out); log("before %x", method<S, int>(stream, 5, int64_t(-50), 0u, &at) < 0);
    log("size %x", method<S, int>(stream, 6, uint64_t(20))); uint64_t status[10] = {}; log("stat %x", method<S, int>(stream, 12, static_cast<uint64_t*>(status), 1u)); log("%d %d", int(status[1]), int(status[2]));
    method<S, uint32_t>(stream, 2);

    Guid a{}, b{};
    log("guid %x %x", S::template call<int>("CoCreateGuid", &a), S::template call<int>("CoCreateGuid", &b)); log("%d %d %d", a != b, a.c >> 12, a.d[0] >> 6);
    log("class %x", S::template call<int>("CoCreateInstance", &kThing, uint64_t(0), 1u, &kIidUnknown, &o)); log("null %d", o == nullptr);
    void* p = S::template call<void*>("CoTaskMemAlloc", uint64_t(100));
    p = S::template call<void*>("CoTaskMemRealloc", p, uint64_t(1000)); log("memory %d", p != nullptr); S::template call<void>("CoTaskMemFree", p); S::template call<void>("CoTaskMemFree", uint64_t(0));
}

template <class S> void random_numbers(Log& log) {
    uint8_t a[37] = {}, b[37] = {};
    log("%x %x", S::template call<int>("BCryptGenRandom", uint64_t(0), static_cast<uint8_t*>(a), 35u, 2u), S::template call<int>("BCryptGenRandom", uint64_t(0), static_cast<uint8_t*>(b), 35u, 2u));
    log("differ %d end %d %d", std::memcmp(a, b, 35) != 0, a[35], a[36]);
    log("no buffer %x", S::template call<int>("BCryptGenRandom", uint64_t(0), uint64_t(0), 16u, 2u)); log("no algorithm %x", S::template call<int>("BCryptGenRandom", uint64_t(0), static_cast<uint8_t*>(a), 16u, 0u));
}
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!open_library("combase.dll")) return 77;
    COMPARE_DLL(strings); COMPARE_DLL(objects);
    if (open_library("bcrypt.dll")) COMPARE_DLL(random_numbers);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
