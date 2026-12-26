// The profile: what a title reads of it, and what happens when it leaves and comes back.
#include "title.hpp"

using namespace title;

int main() {
    nue_test::Engine engine;
    SystemConfig config;
    config.user_name = "Jugadora";
    configure(config);
    add_builtin_libraries();
    xbox::add_xbox();
    X64Context& c = current();
    const GuestRef users = factory(c, u"Windows.Xbox.System.User", {0xB4F23A93, 0x7FC6, 0x4A50, {0xB1, 0x53, 0x95, 0x00, 0x16, 0x38, 0x9E, 0x50}});
    const GuestRef list = object(c, users.get(), 9);
    CHECK(value<uint32_t>(c, list.get(), 7) == 1);
    const GuestRef user = object(c, list.get(), 6, 0);
    CHECK(object(c, list.get(), 6, 0).get() == user.get());                                     // the same one each time
    CHECK(as(c, user.get(), {0xA2C2223E, 0x2F00, 0x44E2, {0x89, 0x7E, 0x01, 0x5B, 0xCE, 0xB8, 0x77, 0x17}}).get() == user.get());
    // the identifiers that a real title has for these collections
    const GuestRef iterable = as(c, list.get(), {0x1E1813FD, 0xF62E, 0x5198, {0xB2, 0x07, 0x9A, 0xA8, 0x77, 0x14, 0x7C, 0x08}});
    CHECK(as(c, object(c, iterable.get(), 6).get(), {0xC18E8FCB, 0x754F, 0x57EE, {0x9A, 0xC8, 0x52, 0xF4, 0xD6, 0xEB, 0xD9, 0x50}}));
    CHECK(as(c, list.get(), {0x39CF85CC, 0xA83F, 0x5BCD, {0x9B, 0x68, 0xD4, 0xD5, 0xCC, 0xCB, 0x6A, 0x9F}}).get() == list.get());
    const GuestRef info = object(c, user.get(), 9);
    CHECK(same(string(c, info.get(), 6), "Jugadora"));
    CHECK(same(string(c, info.get(), 9), "Jugadora"));
    CHECK(!value<bool>(c, user.get(), 10) && value<bool>(c, user.get(), 11));
    CHECK(same(string(c, user.get(), 15), "1"));
    CHECK(method(c, user.get(), 6) == E_NotImpl);                                               // a place that no title has shown

    // Tokens: no connection. The operation starts and fails, as when the console cannot reach the service.
    void* operation = nullptr;
    CHECK(method(c, user.get(), 17, static_cast<HString>(Text("GET")), static_cast<HString>(Text("https://example.invalid/")), static_cast<HString>(nullptr), 0u, nullptr, &operation) == S_Ok && operation);
    const GuestRef kept = GuestRef::take(operation);
    CHECK_EQ(finish(c, operation), 3);
    void* none = nullptr;
    CHECK(method(c, operation, 8, &none) == int32_t(0x800704CF) && !none);

    std::string story;
    int64_t added = 0, removed = 0;
    const GuestRef on_added = handler([&](X64Context& c, void*, void* a) { story += object(c, a, 6).get() == user.get() ? "added " : "another "; return S_Ok; });
    const GuestRef on_removed = handler([&](X64Context& c, void*, void* a) { story += object(c, a, 6).get() == user.get() ? "removed " : "another "; return S_Ok; });
    CHECK(method(c, users.get(), 10, on_added.get(), &added) == S_Ok && method(c, users.get(), 12, on_removed.get(), &removed) == S_Ok);
    xbox::set_user_present(true);                                                               // it was: nothing to tell
    xbox::set_user_present(false);
    CHECK(value<uint32_t>(c, object(c, users.get(), 9).get(), 7) == 0 && !value<bool>(c, user.get(), 11));
    xbox::set_user_present(true);
    CHECK(value<uint32_t>(c, object(c, users.get(), 9).get(), 7) == 1);
    CHECK(method(c, users.get(), 11, added) == S_Ok && method(c, users.get(), 13, removed) == S_Ok);
    xbox::set_user_present(false);
    CHECK(same(story, "removed added "));
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
