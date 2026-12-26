// vccorlib110 of the layer against the one that comes with Windows programs.
#include "thrown.hpp"
#include "nue_legacy/xone/winrt.hpp"
using namespace both;

namespace {
template <class S, class R, class... A> R method(void* object, unsigned slot, A... a) {
    const uint64_t f = (*static_cast<uint64_t**>(object))[slot];
    if constexpr (std::is_same_v<S, Ours>) return call_guest<R>(current(), f, object, a...); else return reinterpret_cast<R (*)(void*, A...)>(f)(object, a...);
}
#if defined(_WIN32)
extern "C" __declspec(dllimport) const wchar_t* __stdcall WindowsGetStringRawBuffer(void*, uint32_t*);
extern "C" __declspec(dllimport) int32_t __stdcall RoInitialize(int32_t);
#endif
template <class S> std::string text(void* h) {
    if (!h) return "''";
    if constexpr (std::is_same_v<S, Ours>) return "'" + text_of(static_cast<HString>(h)) + "'";
#if defined(_WIN32)
    else { uint32_t n = 0; const wchar_t* p = WindowsGetStringRawBuffer(h, &n); return "'" + layer::utf8(reinterpret_cast<const char16_t*>(p), n) + "'"; }
#else
    else return "";
#endif
}
constexpr Guid kPrintable{0xDE0CBAEB, 0x8065, 0x4A45, {0x96, 0xB1, 0xC9, 0xD4, 0x43, 0xF9, 0xBA, 0xB3}}, kEquatable{0xDE0CBAEC, 0xE077, 0x4E92, {0x84, 0xBE, 0xC6, 0xD4, 0x8D, 0xCA, 0x30, 0x06}},
    kClosable{0x30D5A829, 0x7FA4, 0x4026, {0x83, 0xBB, 0xD7, 0x5B, 0xAE, 0x4E, 0xA9, 0x9E}}, kPropertyValue{0x4BD682DD, 0x7554, 0x40E9, {0x9A, 0x9B, 0x82, 0x65, 0x4E, 0xDE, 0x7E, 0x62}}, kNobody{1, 2, 3, {4}};
template <class S> std::string class_of(void* object) { void* name = nullptr; method<S, int32_t>(object, 4, &name); return text<S>(name); }
template <class S> std::string iids_of(void* object) {
    uint32_t n = 99;
    Guid* list = nullptr;
    const int32_t r = method<S, int32_t>(object, 3, &n, &list);
    std::string s = std::to_string(r) + " " + std::to_string(n);
    for (uint32_t i = 0; i < n; ++i) s += " " + text_of(list[i]);
    return s;
}
}  // namespace

template <class S> void raised(Log& log) {
#define RAISES(name) log(name " %s", thrown([] { S::template call<void>("?__abi_WinRTraise" name "Exception@@YAXXZ"); }).c_str())
    RAISES("AccessDenied"); RAISES("ChangedState"); RAISES("ClassNotRegistered"); RAISES("Disconnected"); RAISES("Failure"); RAISES("InvalidArgument"); RAISES("InvalidCast"); RAISES("NotImplemented"); RAISES("NullReference");
    RAISES("ObjectDisposed"); RAISES("OperationCanceled"); RAISES("OutOfBounds"); RAISES("OutOfMemory"); RAISES("WrongThread");
    for (const uint32_t code : {0x80070020u, 0x80004002u, 0x8007000Eu, 0x80004005u, 0u, 1u, 0x80190194u})
        log("COM %x %s", code, thrown([&] { S::template call<void>("?__abi_WinRTraiseCOMException@@YAXJ@Z", int32_t(code)); }).c_str());
}

template <class S> void exceptions(Log& log) {
    for (const uint32_t code : {0x80004001u, 0x80004002u, 0x80004003u, 0x80004004u, 0x80004005u, 0x80070005u, 0x8007000Eu, 0x80070057u, 0x8000000Bu, 0x8000000Cu, 0x80040154u, 0x8001010Eu, 0x80010108u, 0x80000013u, 0x80070020u, 0x8FFF1234u}) {
        for (const char* how : {"?CreateException@Exception@Platform@@SAPE$AAV12@H@Z", "?ReCreateException@Exception@Platform@@SAPE$AAV12@H@Z"}) {
            void* e = S::template call<void*>(how, int32_t(code));
            uint32_t written = 0;
            std::memcpy(&written, static_cast<uint8_t*>(e) + 0x40, 4);
            int32_t trust = 9;
            log("%x class %s", code, class_of<S>(e).c_str());
            log("code %x iids %s", written, iids_of<S>(e).c_str());
            log("trust %x", method<S, int32_t>(e, 5, &trust));
            log("%d", trust);
            const uint32_t more = method<S, uint32_t>(e, 1);
            const uint32_t fewer = method<S, uint32_t>(e, 2);
            log("references %u %u", more, fewer);
            for (const Guid* iid : {&kIidUnknown, &kIidInspectable, &kPrintable, &kEquatable, &kClosable, &kIidAgileObject, &kPropertyValue, &kNobody}) {
                void* p = nullptr;
                const int32_t r = method<S, int32_t>(e, 0, iid, &p);
                log("query %x at %d", r, p ? int(static_cast<uint8_t*>(p) - static_cast<uint8_t*>(e)) : -1);
                if (p) method<S, uint32_t>(p, 2);
            }
            const bool same = S::template call<bool>("?Equals@Object@Platform@@QE$AAA_NPE$AAV12@@Z", e, e);
            log("equals %d", same);
            log("back %x", S::template call<int32_t>("?ReCreateFromException@Details@Platform@@YAJPE$AAVException@2@@Z", e));
            log("released %u", method<S, uint32_t>(e, 2));
        }
    }
    void* unknown = S::template call<void*>("?CreateException@Exception@Platform@@SAPE$AAV12@H@Z", int32_t(0x8FFF1234));
    log("no text %s", text<S>(S::template call<void*>("?get@Message@Exception@Platform@@QE$AAAPE$AAVString@3@XZ", unknown)).c_str());
    void* known = S::template call<void*>("?CreateException@Exception@Platform@@SAPE$AAV12@H@Z", E_AccessDenied);
    const std::string t = text<S>(S::template call<void*>("?get@Message@Exception@Platform@@QE$AAAPE$AAVString@3@XZ", known));      // in the language of each system
    log("text %d ends a line %d", t.size() > 5, t.size() > 3 && t.substr(t.size() - 3) == "\r\n'");
    log("create 0: %s", thrown([] { S::template call<void*>("?CreateException@Exception@Platform@@SAPE$AAV12@H@Z", 0); }).c_str());
    for (const char* name : {"??0FailureException@Platform@@QE$AAA@XZ", "??0NotImplementedException@Platform@@QE$AAA@XZ", "??0OutOfBoundsException@Platform@@QE$AAA@XZ", "??0DisconnectedException@Platform@@QE$AAA@XZ", "??0COMException@Platform@@QE$AAA@H@Z"}) {
        void* place = S::template call<void*>("?AllocateException@Heap@Details@Platform@@SAPEAX_K@Z", uint64_t(0x88));
        void* e = S::template call<void*>(name, place, int32_t(0x80004002));
        log("constructed %d %s", e == place, class_of<S>(e).c_str());
        const std::string s = thrown([&] { S::template call<void>("?__abi_WinRTraiseFailureException@@YAXXZ"); });
        log("released %u", method<S, uint32_t>(e, 2));
    }
    log("constructed 0: %s", thrown([] { S::template call<void*>("??0COMException@Platform@@QE$AAA@H@Z", S::template call<void*>("?AllocateException@Heap@Details@Platform@@SAPEAX_K@Z", uint64_t(0x88)), 0); }).c_str());
}

struct Descriptor { const char16_t* name; int32_t id; };
template <class S> void types(Log& log) {
    static Descriptor kOne{u"Some.Class", 0}, kSame{u"Some.Class", 0}, kOther{u"Other", 0}, kOtherId{u"Some.Class", 9};
    const auto make = [](const Descriptor& d) { return S::template call<void*>("?__abi_make_type_id@@YAPE$AAVType@Platform@@AEBU__abi_type_descriptor@@@Z", &d); };
    void *a = make(kOne), *b = make(kSame), *o = make(kOther), *i = make(kOtherId), *again = make(kOne);
    log("new %d", a != b);
    log("name %s", text<S>(S::template call<void*>("?get@FullName@Type@Platform@@QE$AAAPE$AAVString@3@XZ", a)).c_str());
    log("class %s", class_of<S>(a).c_str());
    log("iids %s", iids_of<S>(a).c_str());
    for (void* x : {again, b, o, i, static_cast<void*>(nullptr)}) log("equal %d", S::template call<bool>("?Equals@Object@Platform@@QE$AAA_NPE$AAV12@@Z", a, x));
    for (const bool printable : {true, false}) log("text %s", text<S>(S::template call<void*>("?__abi_ObjectToString@__abi_details@@YAPE$AAVString@Platform@@PE$AAVObject@3@_N@Z", a, printable)).c_str());
    log("null %s", text<S>(S::template call<void*>("?__abi_ObjectToString@__abi_details@@YAPE$AAVString@Platform@@PE$AAVObject@3@_N@Z", static_cast<void*>(nullptr), true)).c_str());
    for (void* x : {a, b, o, i, again}) log("released %u", method<S, uint32_t>(x, 2));
}

template <class S> void values(Log& log) {
    struct { int32_t id; const char* what; alignas(8) uint8_t raw[16]; } all[] = {
        {3, "boolean", {1}}, {4, "char", {'A', 0}}, {6, "u8", {200}}, {7, "i16", {0x18, 0xFC}}, {8, "u16", {0xFF, 0xFF}}, {9, "i32", {0xFB, 0xFF, 0xFF, 0xFF}}, {10, "u32", {0, 0x28, 0x6B, 0xEE}}, {11, "i64", {0, 0, 0, 0, 0, 0, 0, 0x80}},
        {12, "u64", {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}}, {13, "f32", {}}, {14, "f64", {}}, {14, "f64 large", {}}, {14, "f64 small", {}}, {16, "date", {1, 2, 3}}, {19, "span", {9}}, {20, "point", {}}, {21, "size", {}}, {22, "rect", {}},
        {23, "guid", {0x78, 0x56, 0x34, 0x12, 0xBC, 0x9A, 0xF0, 0xDE, 1, 2, 3, 4, 5, 6, 7, 0xAB}}, {0, "0", {}}, {1, "1", {}}, {2, "2", {}}, {5, "5", {}}, {15, "15", {}}, {17, "17", {}}, {18, "18", {}}, {24, "24", {}},
    };
    const float f = 3172.46f, xy[4] = {1.5f, -2.0f, 30.0f, 4.0f};
    const double d = 2393740.5, large = 1e100, small = 1.25e-7;
    std::memcpy(all[9].raw, &f, 4); std::memcpy(all[10].raw, &d, 8); std::memcpy(all[11].raw, &large, 8); std::memcpy(all[12].raw, &small, 8);
    for (int i = 15; i < 18; ++i) std::memcpy(all[i].raw, xy, 16);
    void* made[32] = {};
    int n = 0;
    for (const auto& v : all) {
        const Descriptor type{u"T", v.id};
        void* t = S::template call<void*>("?__abi_make_type_id@@YAPE$AAVType@Platform@@AEBU__abi_type_descriptor@@@Z", &type);
        void* o = S::template call<void*>("?CreateValue@Details@Platform@@YAPE$AAVObject@2@PE$AAVType@2@PEBX@Z", t, static_cast<const uint8_t*>(v.raw));
        method<S, uint32_t>(t, 2);
        log("%s made %d", v.what, o != nullptr);
        if (!o) continue;
        made[n++] = o;
        log("class %s", class_of<S>(o).c_str());
        log("text %s", text<S>(S::template call<void*>("?__abi_ObjectToString@__abi_details@@YAPE$AAVString@Platform@@PE$AAVObject@3@_N@Z", o, true)).c_str());
        void* p = nullptr;
        log("query %x", method<S, int32_t>(o, 0, &kPropertyValue, &p));
        if (!p) continue;
        uint32_t count = 0;
        Guid* list = nullptr;
        method<S, int32_t>(o, 3, &count, &list);
        log("iids %s", iids_of<S>(o).c_str());
        for (uint32_t k = 0; k < count; ++k) if (list[k] != kPropertyValue && list[k] != kIidWeakReferenceSource) {       // IReference<T>, whose identifier depends on T
            void* reference = nullptr;
            alignas(8) uint8_t out[16] = {};
            const int32_t found = method<S, int32_t>(o, 0, &list[k], &reference);
            log("%s %x", text_of(list[k]).c_str(), found);
            if (!reference) continue;
            const int32_t r = method<S, int32_t>(reference, 6, static_cast<uint8_t*>(out));
            log("value %x same %d", r, !std::memcmp(out, v.raw, v.id == 23 || v.id == 22 ? 16 : v.id == 13 || v.id == 9 ? 4 : 1));
            method<S, uint32_t>(reference, 2);
        }
        int32_t type_code = -1;
        bool numeric = false;
        method<S, int32_t>(p, 6, &type_code);
        method<S, int32_t>(p, 7, &numeric);
        log("type %d numeric %d", type_code, numeric);
        for (unsigned slot = 8; slot < 26; ++slot) {
            alignas(8) uint8_t out[16] = {};
            const int32_t r = method<S, int32_t>(p, slot, static_cast<uint8_t*>(out));
            uint64_t word[2];
            std::memcpy(word, out, 16);
            if (slot == 19 && r >= 0) { log("get text %s", text<S>(reinterpret_cast<void*>(word[0])).c_str()); continue; }
            log("get %u %x %llx %llx", slot, r, r < 0 ? 0ull : (unsigned long long)word[0], r < 0 ? 0ull : (unsigned long long)word[1]);
        }
        method<S, uint32_t>(p, 2);
    }
    void* weak = S::template call<void*>("?GetWeakReference@Details@Platform@@YAPEAU__abi_IUnknown@@QE$ADVObject@2@@Z", made[0]);
    void* strong = nullptr;
    log("resolve %x", method<S, int32_t>(weak, 3, &kIidUnknown, &strong));
    log("alive %d", strong == made[0]);
    log("references %u", method<S, uint32_t>(strong, 2));
    for (int i = 0; i < n; ++i) { std::string s; for (int k = 0; k < n; ++k) s += S::template call<bool>("?Equals@Object@Platform@@QE$AAA_NPE$AAV12@@Z", made[i], made[k]) ? '1' : '0'; log("equal %s", s.c_str()); }
    for (int i = 0; i < n; ++i) log("released %u", method<S, uint32_t>(made[i], 2));
    log("resolve %x", method<S, int32_t>(weak, 3, &kIidUnknown, &strong));
    log("gone %d", strong == nullptr);
    log("released %u", method<S, uint32_t>(weak, 2));
}

template <class S> void numbers(Log& log) {
    const int32_t i = -5; const uint32_t u = 4000000000u; const uint64_t q = 12345678901234567890ull; const uint16_t w = 65535; const bool yes = true, no = false; const int64_t l = INT64_MIN; const uint8_t b = 255; const int16_t h = -32768;
    const auto show = [&](const char* name, const void* p) { log("%s", text<S>(S::template call<void*>(name, p)).c_str()); };
    show("?ToString@int32@default@@QEAAPE$AAVString@Platform@@XZ", &i); show("?ToString@uint32@default@@QEAAPE$AAVString@Platform@@XZ", &u); show("?ToString@uint64@default@@QEAAPE$AAVString@Platform@@XZ", &q);
    show("?ToString@uint16@default@@QEAAPE$AAVString@Platform@@XZ", &w); show("?ToString@Boolean@Platform@@QEAAPE$AAVString@2@XZ", &yes); show("?ToString@Boolean@Platform@@QEAAPE$AAVString@2@XZ", &no);
    show("?ToString@int64@default@@QEAAPE$AAVString@Platform@@XZ", &l); show("?ToString@uint8@default@@QEAAPE$AAVString@Platform@@XZ", &b); show("?ToString@int16@default@@QEAAPE$AAVString@Platform@@XZ", &h);
    const Guid g{0x12345678, 0x9ABC, 0xDEF0, {1, 2, 3, 4, 5, 6, 7, 0xAB}};
    show("?ToString@Guid@Platform@@QEAAPE$AAVString@2@XZ", &g);
    for (const double d : {0.0, 1.0, -1.5, 0.1, 100000.0, 999999.5, 1e6, 1e15, 1.0 / 3, 1e-5, 0.0001, 1e300, 5e-324}) {
        const float f = float(d > 1e30 ? 1e30 : d);
        show("?ToString@float64@default@@QEAAPE$AAVString@Platform@@XZ", &d); show("?ToString@float32@default@@QEAAPE$AAVString@Platform@@XZ", &f);
    }
}

// A delegate, or any object, as a title has it.
struct Thing { const uint64_t *table, *second; int references; bool agile; bool weak; Thing* target; };
int32_t thing_query(Thing* t, const Guid* iid, void** out) {
    static constexpr Guid kWeak{0x38, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    if (*iid == kIidUnknown || *iid == kIidInspectable || (t->agile && *iid == kIidAgileObject) || (t->weak && *iid == kWeak)) { *out = t; ++t->references; return 0; }
    *out = nullptr;
    return E_NoInterface;
}
uint32_t thing_add(Thing* t) { return uint32_t(++t->references); }
uint32_t thing_release(Thing* t) { return uint32_t(--t->references); }
int32_t thing_resolve(Thing* t, void* second, void** third) {       // GetWeakReference(out) or Resolve(iid, out)
    if (!t->target) { *third = nullptr; return 0; }
    void** out = t->weak ? static_cast<void**>(second) : third;
    *out = t->target;
    ++t->target->references;
    return 0;
}
int32_t thing_source(Thing* t, void** out) { *out = t->target; ++t->target->references; return 0; }
int32_t thing_name(Thing*, void** out) { *out = nullptr; return 0; }
template <class S> Thing make_thing(bool weak_source = false) {
    static const uint64_t table[] = {S::template callback<&thing_query>(), S::template callback<&thing_add>(), S::template callback<&thing_release>(), S::template callback<&thing_resolve>(), S::template callback<&thing_name>()};
    static const uint64_t source[] = {S::template callback<&thing_query>(), S::template callback<&thing_add>(), S::template callback<&thing_release>(), S::template callback<&thing_source>(), S::template callback<&thing_name>()};
    return {weak_source ? source : table, nullptr, 1, true, weak_source, nullptr};
}

template <class S> void events(Log& log) {
    void* source = &source;
    uint64_t lock[2] = {};
    constexpr const char *kAdd = "?EventSourceAdd@Details@Platform@@YA?AVEventRegistrationToken@Foundation@Windows@@PEAPEAXPEAUEventLock@12@PE$AAVDelegate@2@@Z", *kRemove = "?EventSourceRemove@Details@Platform@@YAXPEAPEAXPEAUEventLock@12@VEventRegistrationToken@Foundation@Windows@@@Z",
        *kArray = "?EventSourceGetTargetArray@Details@Platform@@YAPEAXPEAXPEAUEventLock@12@@Z", *kSize = "?EventSourceGetTargetArraySize@Details@Platform@@YAIPEAX@Z", *kEvent = "?EventSourceGetTargetArrayEvent@Details@Platform@@YAPEAXPEAXI@Z";
    S::template call<void>("?EventSourceInitialize@Details@Platform@@YAXPEAPEAX@Z", &source);
    log("null %d", source == nullptr);
    log("no array %d", S::template call<void*>(kArray, source, static_cast<uint64_t*>(lock)) == nullptr);
    Thing a = make_thing<S>(), b = make_thing<S>(), c = make_thing<S>();
    uint64_t tokens[3];
    int i = 0;
    for (Thing* t : {&a, &b, &c}) { tokens[i] = S::template call<uint64_t>(kAdd, &source, static_cast<uint64_t*>(lock), t); ++i; }
    log("tokens %d %d", tokens[0] && tokens[1] && tokens[2], tokens[0] != tokens[1] && tokens[1] != tokens[2] && tokens[0] != tokens[2]);
    log("references %d %d %d", a.references, b.references, c.references);
    void* array = S::template call<void*>(kArray, source, static_cast<uint64_t*>(lock));
    log("size %u", S::template call<uint32_t>(kSize, array));
    for (uint32_t k = 0; k < 3; ++k) { void* d = S::template call<void*>(kEvent, array, k); log("target %u %d", k, d == &a ? 0 : d == &b ? 1 : d == &c ? 2 : -1); if (d) method<S, uint32_t>(d, 2); }
    S::template call<void>(kRemove, &source, static_cast<uint64_t*>(lock), tokens[1]);
    log("while held %u %d", S::template call<uint32_t>(kSize, array), b.references);
    log("released %u", method<S, uint32_t>(array, 2));
    log("references %d %d %d", a.references, b.references, c.references);
    S::template call<void>(kRemove, &source, static_cast<uint64_t*>(lock), tokens[1]);
    S::template call<void>(kRemove, &source, static_cast<uint64_t*>(lock), uint64_t(0));
    array = S::template call<void*>(kArray, source, static_cast<uint64_t*>(lock));
    log("size %u", S::template call<uint32_t>(kSize, array));
    for (uint32_t k = 0; k < 2; ++k) { void* d = S::template call<void*>(kEvent, array, k); log("target %u %d", k, d == &a ? 0 : d == &c ? 2 : -1); method<S, uint32_t>(d, 2); }
    method<S, uint32_t>(array, 2);
    const uint64_t again = S::template call<uint64_t>(kAdd, &source, static_cast<uint64_t*>(lock), &a);
    log("twice %d %d", a.references, again != tokens[0]);
    for (const uint64_t t : {again, tokens[0], tokens[2]}) { S::template call<void>(kRemove, &source, static_cast<uint64_t*>(lock), t); log("left %d %d, %d", a.references, c.references, source != nullptr); }
    S::template call<uint64_t>(kAdd, &source, static_cast<uint64_t*>(lock), &c);
    S::template call<void>("?EventSourceUninitialize@Details@Platform@@YAXPEAPEAX@Z", &source);
    log("end %d %d", c.references, source == nullptr);
    log("no delegate %s", thrown([&] { S::template call<uint64_t>(kAdd, &source, static_cast<uint64_t*>(lock), static_cast<void*>(nullptr)); }).c_str());
    log("lock free %d", lock[0] == 0 && lock[1] == 0);
}

template <class S> void references(Log& log) {
    constexpr const char *kGet = "?GetWeakReference@Details@Platform@@YAPEAU__abi_IUnknown@@QE$ADVObject@2@@Z", *kResolve = "?ResolveWeakReference@Details@Platform@@YAPE$AAVObject@2@AEBU_GUID@@PEAPEAU__abi_IUnknown@@@Z";
    Thing object = make_thing<S>(true), weak = make_thing<S>(), plain = make_thing<S>();
    object.target = &weak;
    weak.target = &object;
    void* w = S::template call<void*>(kGet, &object);
    log("weak %d references %d %d", w == &weak, object.references, weak.references);
    void* o = S::template call<void*>(kResolve, &kIidInspectable, &w);
    log("strong %d references %d %d", o == &object, object.references, weak.references);
    weak.target = nullptr;
    o = S::template call<void*>(kResolve, &kIidInspectable, &w);
    log("dead %d %d references %d", o == nullptr, w == nullptr, weak.references);
    o = S::template call<void*>(kResolve, &kIidInspectable, &w);
    log("none %d", o == nullptr);
    log("no source %s", thrown([&] { S::template call<void*>(kGet, &plain); }).c_str());
    void* context = S::template call<void*>("?GetObjectContext@Details@Platform@@YAPEAUIUnknown@@XZ");
    void* same = S::template call<void*>("?GetObjectContext@Details@Platform@@YAPEAUIUnknown@@XZ");
    log("context %d %d", context != nullptr, context == same);
    const int before = plain.references;
    log("release %x", S::template call<int32_t>("?ReleaseInContextImpl@Details@Platform@@YAJPEAUIUnknown@@0@Z", &plain, context));
    log("references %d", plain.references - before);
}

template <class S> void boxes(Log& log) {
    Thing object = make_thing<S>();
    int i = 0;
    for (const char* name : {"?GetIBoxVtable@Details@Platform@@YAPEAXPEAX@Z", "?GetIBoxArrayVtable@Details@Platform@@YAPEAXPEAX@Z"}) {
        object.second = S::template call<const uint64_t*>(name, &object);
        void* p = &object.second;
        int32_t type = -1;
        bool numeric = true;
        log("type %x", method<S, int32_t>(p, 6, &type));
        if (!i++) log("%d", type);
        log("numeric %x", method<S, int32_t>(p, 7, &numeric));
        log("%d", numeric);
        for (unsigned slot = 8; slot < 26; ++slot) { uint64_t out[2] = {}; log("get %u %x", slot, method<S, int32_t>(p, slot, static_cast<uint64_t*>(out))); }
    }
}

template <class S> void small(Log& log) {
    log("initialize %x", S::template call<int32_t>("?InitializeData@Details@Platform@@YAJH@Z", 2));
    log("again %x", S::template call<int32_t>("?InitializeData@Details@Platform@@YAJH@Z", 0));
    int32_t count = -1;
    char16_t** words = S::template call<char16_t**>("?GetCmdArguments@Details@Platform@@YAPEAPEA_WPEAH@Z", &count);
    log("arguments %d ended %d", count, words[count] == nullptr);
    void* p = S::template call<void*>("?Allocate@Heap@Details@Platform@@SAPEAX_K@Z", uint64_t(1000));
    std::memset(p, 7, 1000);
    S::template call<void>("?Free@Heap@Details@Platform@@SAXPEAX@Z", p);
    S::template call<void>("?Free@Heap@Details@Platform@@SAXPEAX@Z", static_cast<void*>(nullptr));
    for (const char* f : {"?Allocate@Heap@Details@Platform@@SAPEAX_K@Z", "?AllocateException@Heap@Details@Platform@@SAPEAX_K@Z"}) {      // zeros, also where something was before
        int dirty = 0;
        for (int i = 0; i < 200; ++i) {
            auto* q = static_cast<uint8_t*>(S::template call<void*>(f, uint64_t(0x88)));
            for (int k = 0; k < 0x88; ++k) dirty += q[k] != 0;
            std::memset(q, 0xEE, 0x88);
            S::template call<void>(f[9] == 'E' ? "?FreeException@Heap@Details@Platform@@SAXPEAX@Z" : "?Free@Heap@Details@Platform@@SAXPEAX@Z", q);
        }
        log("dirty %d", dirty);
    }
    log("too much %s", thrown([] { S::template call<void*>("?Allocate@Heap@Details@Platform@@SAPEAX_K@Z", uint64_t(1) << 60); }).c_str());
    const Guid from[2] = {kPrintable, kEquatable};
    for (const int32_t n : {2, 0}) {
        uint32_t made = 99;
        Guid* list = nullptr;
        log("iids %x", S::template call<int32_t>("?GetIidsFn@@YAJHPEAKPEBU__s_GUID@@PEAPEAVGuid@Platform@@@Z", n, &made, static_cast<const Guid*>(from), &list));
        log("%u %d", made, n ? list[0] == from[0] && list[1] == from[1] && list != from : 1);
    }
    void* factory = &factory;
    log("no class %x", S::template call<int32_t>("?GetActivationFactoryByPCWSTR@@YAJPEAXAEAVGuid@Platform@@PEAPEAX@Z", u"No.Such.Class", &kIidActivationFactory, &factory));
    log("none %d", factory == nullptr);
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!open_library("vccorlib110.dll")) { std::printf("skipped: vccorlib110.dll is not on this computer\n"); return 77; }
#if defined(_WIN32)
    ::RoInitialize(1);
#endif
    catch_throws();
    COMPARE_DLL(small); COMPARE_DLL(raised); COMPARE_DLL(exceptions); COMPARE_DLL(types); COMPARE_DLL(values); COMPARE_DLL(numbers); COMPARE_DLL(events); COMPARE_DLL(references); COMPARE_DLL(boxes);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
