// The collections and the buffers of the layer against the ones of this Windows: the same questions through the tables of functions of both.
#include "nue_legacy/xone/winrt_buffer.hpp"
#include "nue_legacy/xone/winrt_collections.hpp"
#include "nue_legacy/xone/winrt_partial.hpp"
#include "nue_legacy/xone/library.hpp"
#include "both.hpp"

#if defined(_WIN32)
#include <roapi.h>
#include <winstring.h>
#endif

using namespace nue::legacy::xone;

namespace {
struct Item_;
class Item final : public RuntimeObject<Item, Interface<Item_>> {
public:
    static constexpr const char* kName = "Test.Item";
    static constexpr Guid kIids[] = {{0x125E7431, 0xF678, 0x4E8E, {0xB6, 0x70, 0x20, 0xA9, 0xB0, 0x6C, 0x51, 0x2D}}};       // IWwwFormUrlDecoderEntry
    Item() { Interface<Item_>::vtable = vtable_partial<Interface<Item_>, 9, NUE_XONE_IINSPECTABLE(Item), &Item::name, Unseen{}>("Item"); }
    HResult name(HString* out) { *out = make_string("name"); return S_Ok; }
};
constexpr const char* kItem = "{125e7431-f678-4e8e-b670-20a9b06c512d}";

struct Layer {
    template <class... A> static HResult call(void* o, unsigned slot, A... a) { return call_method<HResult>(current(), o, slot, a...); }
};
#if defined(_WIN32)
struct Windows_ {
    template <class... A> static HResult call(void* o, unsigned slot, A... a) { return (*reinterpret_cast<HResult (***)(void*, A...)>(o))[slot](o, a...); }
};
#endif
std::string line(const char* format, ...) { char text[256]; va_list v; va_start(v, format); std::vsnprintf(text, sizeof text, format, v); va_end(v); return std::string(text) + "\n"; }

// A view of three elements: what each function answers, inside and past the end. The view that this Windows gives here is the one of a Uri, which has a code of its
// own for "past the end" (E_INVALIDARG; the documented one, and the other collections', is E_BOUNDS): there it only matters that it fails.
unsigned past(HResult r) { return r < 0 ? 0xBAD : unsigned(r); }
template <class S> std::string walk(void* view) {
    std::string log;
    uint32_t size = 0, index = 9, actual = 9;
    bool found = true, more = false;
    HResult r = S::call(view, 7, &size);
    log += line("size %08x %u", unsigned(r), size);
    void* items[5] = {};
    for (uint32_t i : {0u, 2u, 3u, 0xFFFFFFFFu}) { void* p = nullptr; r = S::call(view, 6, i, &p); log += line("at %u %08x %d", i, past(r), p != nullptr); if (i == 2) items[0] = p; else if (r >= 0 && p) S::call(p, 2); }
    r = S::call(view, 8, items[0], &index, &found); log += line("index %08x %u %d", unsigned(r), index, found);
    index = 9; found = true;
    r = S::call(view, 8, view, &index, &found); log += line("not there %08x %u %d", unsigned(r), index, found);
    S::call(items[0], 2);
    for (uint32_t start : {0u, 1u, 3u, 4u}) for (uint32_t n : {0u, 1u, 5u}) {
        actual = 9;
        r = S::call(view, 9, start, n, items, &actual);
        log += line("many %u %u %08x %u", start, n, unsigned(r), actual);
        if (r >= 0) for (uint32_t i = 0; i < actual; ++i) S::call(items[i], 2);
    }
    static const Guid iterable = collection(kItem).iterable;
    void *it = nullptr, *walker = nullptr;
    r = S::call(view, 0, &iterable, &it); log += line("iterable %08x", unsigned(r));
    r = S::call(it, 6, &walker); log += line("first %08x", unsigned(r));
    for (int i = 0; i < 5; ++i) {
        void* p = nullptr;
        more = false; r = S::call(walker, 7, &more); log += line("has %08x %d", unsigned(r), more);
        r = S::call(walker, 6, &p); log += line("current %08x %d", past(r), p != nullptr);
        if (r >= 0 && p) S::call(p, 2);
        more = false; r = S::call(walker, 8, &more); log += line("next %08x %d", unsigned(r), more);
    }
    S::call(walker, 2);
    S::call(it, 6, &walker);
    actual = 9; r = S::call(walker, 9, 2u, items, &actual); log += line("two %08x %u", unsigned(r), actual);
    for (uint32_t i = 0; i < actual; ++i) S::call(items[i], 2);
    actual = 9; r = S::call(walker, 9, 2u, items, &actual); log += line("the rest %08x %u", unsigned(r), actual);
    for (uint32_t i = 0; i < actual; ++i) S::call(items[i], 2);
    actual = 9; r = S::call(walker, 9, 2u, items, &actual); log += line("none %08x %u", unsigned(r), actual);
    S::call(walker, 2);
    S::call(it, 2);
    return log;
}
template <class S> std::string bytes(void* factory) {
    std::string log;
    void *b = nullptr, *access = nullptr;
    HResult r = S::call(factory, 6, 100u, &b); log += line("create %08x", unsigned(r));
    uint32_t v = 0;
    r = S::call(b, 6, &v); log += line("capacity %08x %u", unsigned(r), v);
    r = S::call(b, 7, &v); log += line("length %08x %u", unsigned(r), v);
    for (uint32_t n : {40u, 100u, 101u}) { r = S::call(b, 8, n); S::call(b, 7, &v); log += line("set %u %08x %u", n, unsigned(r), v); }
    r = S::call(b, 0, &kIidBufferByteAccess, &access); log += line("access %08x", unsigned(r));
    uint8_t* p = nullptr;
    r = S::call(access, 3, &p);
    for (int i = 0; i < 100; ++i) p[i] = uint8_t(i);
    log += line("bytes %08x %d", unsigned(r), p[99]);
    S::call(access, 2);
    log += line("released %d", S::call(b, 2));
    r = S::call(factory, 6, 0u, &b); log += line("empty %08x", unsigned(r));
    S::call(b, 2);
    return log;
}

void same(const char* name, const std::string& layer, const std::string& windows) {
    if (layer != windows) std::printf("%s\n--- layer\n%s--- Windows\n%s", name, layer.c_str(), windows.c_str());
    CHECK(layer == windows);
}

void maps(X64Context& c) {
    const MapKind kind = string_map("{905a0fe0-bc53-11df-8c49-001e4fc686da}", "Windows.Storage.Streams.IBuffer");
    // the identifiers a real title has for IMapView<String, IBuffer>, its pairs and their collections
    CHECK((kind.view == Guid{0x2CFEEC4F, 0xE261, 0x5F4C, {0xAE, 0xE1, 0xC7, 0x85, 0x18, 0xE9, 0xD5, 0xB9}}) && (kind.pair == Guid{0x9114F794, 0x2CEB, 0x5B03, {0x9B, 0x22, 0x36, 0x88, 0x4E, 0x1F, 0x58, 0xB3}}));
    CHECK((kind.pairs.iterable == Guid{0x3C9FFA92, 0x5123, 0x5AC4, {0xB1, 0x11, 0x03, 0xC2, 0x15, 0xF0, 0xC5, 0x1C}}));
    MapView::Entries entries;
    entries.emplace_back(u"one", GuestRef::take(make_buffer("first", 5)));
    entries.emplace_back(u"two", GuestRef::take(make_buffer("second!", 7)));
    const GuestRef map = GuestRef::take(make<MapView>(kind, std::move(entries))->guest());
    const HString two = make_string("two"), three = make_string("three");
    bool has = false;
    void* v = nullptr;
    CHECK(call_method<HResult>(c, map.get(), 8, two, &has) == S_Ok && has && call_method<HResult>(c, map.get(), 8, three, &has) == S_Ok && !has);
    CHECK(call_method<HResult>(c, map.get(), 6, two, &v) == S_Ok);
    std::vector<uint8_t> read;
    CHECK(read_buffer(c, v, read) == S_Ok && std::string(read.begin(), read.end()) == "second!");
    release(c, v);
    CHECK(call_method<HResult>(c, map.get(), 6, three, &v) == E_Bounds && !v);
    drop_string(two); drop_string(three);
    std::string all;
    CHECK(each<void*>(c, map.get(), kind.pairs.iterable, [&](void* pair) {
        const GuestRef kept = GuestRef::take(pair);
        HString key = nullptr;
        void* value = nullptr;
        CHECK(call_method<HResult>(c, pair, 6, &key) == S_Ok && call_method<HResult>(c, pair, 7, &value) == S_Ok);
        const GuestRef buffer = GuestRef::take(value);
        CHECK(read_buffer(c, value, read) == S_Ok);
        all += text_of(key) + "=" + std::string(read.begin(), read.end()) + " ";
        drop_string(key);
        return S_Ok;
    }) == S_Ok);
    CHECK(all == "one=first two=second! ");
}
}  // namespace

int main() {
    add_builtin_libraries();
    X64Context& c = current();
    maps(c);
    const GuestRef item = GuestRef::take(make<Item>()->guest());
    CHECK(call_method<HResult>(c, item.get(), 7) == E_NotImpl && call_method<HResult>(c, item.get(), 8, 1, 2) == E_NotImpl);
    std::vector<GuestRef> three;
    for (int i = 0; i < 3; ++i) three.push_back(GuestRef::take(make<Item>()->guest()));
    const GuestRef view = GuestRef::take(make<VectorView<ObjectItem>>(collection(kItem), three)->guest());
    void* factory = nullptr;
    CHECK(get_activation_factory(c, u"Windows.Storage.Streams.Buffer", {0x71AF914D, 0xC10F, 0x484B, {0xBC, 0x50, 0x14, 0xBC, 0x62, 0x3B, 0x3A, 0x27}}, &factory) == S_Ok);
    const std::string a = walk<Layer>(view.get()), b = bytes<Layer>(factory);
    release(c, factory);
#if defined(_WIN32)
    RoInitialize(RO_INIT_MULTITHREADED);
    HSTRING name, text;
    void *uris = nullptr, *uri = nullptr, *query = nullptr, *buffers = nullptr;
    static constexpr GUID kUris{0x44A9796F, 0x723E, 0x4FDF, {0xA2, 0x18, 0x03, 0x3E, 0x75, 0xB0, 0xC0, 0x84}}, kBuffers{0x71AF914D, 0xC10F, 0x484B, {0xBC, 0x50, 0x14, 0xBC, 0x62, 0x3B, 0x3A, 0x27}};
    WindowsCreateString(L"Windows.Foundation.Uri", 22, &name);
    CHECK(RoGetActivationFactory(name, kUris, &uris) == S_OK);
    WindowsCreateString(L"http://a/?x=1&y=2&z=3", 21, &text);
    CHECK(Windows_::call(uris, 6, text, &uri) == S_OK && Windows_::call(uri, 15, &query) == S_OK);
    static const Guid kView = collection(kItem).view;
    void* real = nullptr;
    CHECK(Windows_::call(query, 0, &kView, &real) == S_OK);
    same("IVectorView", a, walk<Windows_>(real));
    WindowsCreateString(L"Windows.Storage.Streams.Buffer", 30, &name);
    CHECK(RoGetActivationFactory(name, kBuffers, &buffers) == S_OK);
    same("IBuffer", b, bytes<Windows_>(buffers));
#else
    std::printf("%s%s", a.c_str(), b.c_str());
#endif
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
