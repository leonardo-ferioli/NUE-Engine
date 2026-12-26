// Connected storage: a title that saves, reads, lists and deletes; and what is on the disk when an update cannot be done.
#include "storage/store.hpp"
#include "title.hpp"

using namespace title;
namespace fs = std::filesystem;

namespace {
const MapKind& blobs() { static const MapKind k = string_map("{905a0fe0-bc53-11df-8c49-001e4fc686da}"); return k; }
GuestRef buffer(const std::string& s) { return GuestRef::take(make_buffer(s.data(), s.size())); }
GuestRef map(std::vector<std::pair<std::u16string, std::string>> v) {
    MapView::Entries e;
    for (auto& [k, s] : v) e.emplace_back(k, buffer(s));
    return GuestRef::take(make<MapView>(blobs(), std::move(e))->guest());
}
GuestRef names(std::vector<std::u16string> v) { return GuestRef::take(make<VectorView<StringItem>>(collection("string"), std::move(v))->guest()); }

int submit(X64Context& c, void* container, const GuestRef& write, const GuestRef& remove) { const GuestRef a = object(c, container, 8, write.get(), remove.get()); return finish(c, a.get()); }
std::string get(X64Context& c, void* container, std::vector<std::u16string> wanted) {           // "name=bytes ", or the error
    const GuestRef o = object(c, container, 10, names(std::move(wanted)).get());
    as(c, o.get(), async_operation("pinterface({e480ce40-a338-4ada-adcf-272272e48cb9};string;{905a0fe0-bc53-11df-8c49-001e4fc686da})").iid);
    finish(c, o.get());
    void* result = nullptr;
    if (const HResult r = method(c, o.get(), 8, &result); r < 0) { char t[16]; std::snprintf(t, sizeof t, "%08X", unsigned(r)); return t; }
    const GuestRef kept = GuestRef::take(result);
    std::string all;
    CHECK(each<void*>(c, result, blobs().pairs.iterable, [&](void* pair) {
        const GuestRef p = GuestRef::take(pair);
        std::vector<uint8_t> bytes;
        CHECK(read_buffer(c, object(c, pair, 7).get(), bytes) == S_Ok);
        all += string(c, pair, 6) + "=" + std::string(bytes.begin(), bytes.end()) + " ";
        return S_Ok;
    }) == S_Ok);
    return all;
}
struct Info { HString name; uint32_t bytes, padding; };
std::string list(X64Context& c, void* space, const char* prefix) {
    const GuestRef query = object(c, space, 11, static_cast<HString>(Text(prefix))), o = object(c, query.get(), 7);
    as(c, o.get(), async_operation("pinterface({bbe1fa4c-b0e3-4583-baef-1f1b2e483e56};struct(Windows.Xbox.Storage.ContainerInfo;string;u4))").iid);
    CHECK_EQ(finish(c, o.get()), 1);
    const GuestRef view = object(c, o.get(), 8);
    std::string all;
    for (uint32_t i = 0, n = value<uint32_t>(c, view.get(), 7); i < n; ++i) { const Info x = value<Info>(c, view.get(), 6, i); all += text_of(x.name) + ":" + std::to_string(x.bytes) + " "; drop_string(x.name); }
    return all;
}
int32_t room(X64Context& c, void* space) { const GuestRef o = object(c, space, 12); CHECK_EQ(finish(c, o.get()), 1); return value<int32_t>(c, o.get(), 8); }

void files(const std::string& user) {                                                           // the folder itself, without a title
    using namespace xbox::storage;
    Store s("user:other/", 100);
    CHECK(s.update(u"a", {{u"x", Bytes(60)}}) == Result::Ok && s.update(u"b", {{u"x", Bytes(41)}}) == Result::NoRoom && s.room() == 40);
    CHECK(s.update(u"a", {{u"x", Bytes(100)}}) == Result::Ok && s.room() == 0);                 // what it replaces makes room
    CHECK(s.update(u"a", {{u"x", Bytes(10, 7)}, {u"y", Bytes()}}) == Result::Ok && s.room() == 90);
    CHECK(s.update(u"A", {{u"with%, \n and \u00F1", Bytes(1)}}) == Result::Ok);                  // two names that a file system may take for one
    Bytes b;
    CHECK(s.read(u"a", u"x", b) == Result::Ok && b == Bytes(10, 7) && s.read(u"a", u"y", b) == Result::Ok && b.empty() && s.read(u"A", u"x", b) == Result::NotFound);
    CHECK(s.read(u"A", u"with%, \n and \u00F1", b) == Result::Ok && b.size() == 1);
    CHECK_EQ(s.list(u"").size(), size_t(2));
    // An update that ends before its index: the blob's file is there, and the container is what it was.
    fs::path dir;
    for (const auto& e : fs::directory_iterator(user + "/other")) if (e.path().filename().string()[0] == 'a') dir = e.path();
    nue_test::write_file((dir / "77").generic_string(), "half of someth");
    CHECK(s.read(u"a", u"x", b) == Result::Ok && b == Bytes(10, 7));
    CHECK(s.update(u"a", {{u"z", Bytes(1)}}) == Result::Ok && !fs::exists(dir / "77"));          // the next one cleans up
    int count = 0;
    for (const auto& e : fs::directory_iterator(dir)) { (void)e; ++count; }
    CHECK_EQ(count, 4);                                                                         // the index, x, y and z
    nue_test::write_file((dir / "index").generic_string(), "something else");
    CHECK(s.read(u"a", u"x", b) == Result::NotFound);
    CHECK(s.remove(u"A") == Result::Ok && s.remove(u"A") == Result::Ok && s.list(u"").empty());
}
}  // namespace

int main() {
    nue_test::Engine engine;
    configure({});
    add_builtin_libraries();
    xbox::add_xbox({.save_quota = 1000});
    X64Context& c = current();
    const GuestRef users = factory(c, u"Windows.Xbox.System.User", {0xB4F23A93, 0x7FC6, 0x4A50, {0xB1, 0x53, 0x95, 0x00, 0x16, 0x38, 0x9E, 0x50}});
    const GuestRef user = object(c, object(c, users.get(), 9).get(), 6, 0);
    const GuestRef statics = factory(c, u"Windows.Xbox.Storage.ConnectedStorageSpace", {0x07020414, 0xB3E9, 0x47C8, {0xA3, 0x6F, 0xF2, 0x4E, 0x2D, 0xC6, 0x55, 0x73}});
    void* none = nullptr;
    CHECK(method(c, statics.get(), 6, static_cast<void*>(nullptr), &none) == E_InvalidArg && !none);
    const GuestRef opening = object(c, statics.get(), 6, user.get());
    CHECK_EQ(finish(c, opening.get()), 1);
    const GuestRef space = object(c, opening.get(), 8);
    CHECK(same(list(c, space.get(), ""), ""));
    CHECK_EQ(room(c, space.get()), 1000);

    const GuestRef career = object(c, space.get(), 9, static_cast<HString>(Text("Career/1"))), photos = object(c, space.get(), 9, static_cast<HString>(Text("Photos")));
    CHECK(same(get(c, career.get(), {u"money"}), "80830008"));
    CHECK_EQ(submit(c, career.get(), map({{u"money", "100"}, {u"cars", "three of them"}}), {}), 1);
    CHECK_EQ(submit(c, photos.get(), map({{u"one", std::string(500, 'p')}}), {}), 1);
    CHECK(same(get(c, career.get(), {u"cars", u"money", u"cars"}), "cars=three of them money=100 "));
    CHECK(same(get(c, career.get(), {u"cars", u"nothing"}), "80830008"));
    CHECK_EQ(submit(c, career.get(), map({{u"money", "7"}}), names({u"cars"})), 1);
    CHECK(same(get(c, career.get(), {u"money"}), "money=7 "));
    CHECK(same(get(c, career.get(), {u"cars"}), "80830008"));
    CHECK(same(list(c, space.get(), ""), "Career/1:1 Photos:500 "));
    CHECK(same(list(c, space.get(), "Car"), "Career/1:1 "));
    CHECK_EQ(room(c, space.get()), 499);
    CHECK_EQ(submit(c, career.get(), map({{u"money", std::string(600, '9')}, {u"new", "x"}}), names({u"money"})), 3);        // no room: nothing of it is done
    CHECK(same(get(c, career.get(), {u"money"}), "money=7 "));

    // Many at once, without waiting: they are done in order.
    std::vector<GuestRef> all;
    for (int i = 0; i < 40; ++i) all.push_back(object(c, career.get(), 8, map({{u"money", std::to_string(i)}}).get(), static_cast<void*>(nullptr)));
    CHECK(same(get(c, career.get(), {u"money"}), "money=39 "));
    for (const GuestRef& a : all) CHECK_EQ(finish(c, a.get()), 1);

    const GuestRef removing = object(c, space.get(), 10, static_cast<HString>(Text("Photos")));
    CHECK_EQ(finish(c, removing.get()), 1);
    CHECK(same(list(c, space.get(), ""), "Career/1:2 "));
    files(engine.user);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
