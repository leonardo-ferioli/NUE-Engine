// Names. No question of these tests leaves the machine: the slow answers come from the test itself.
#include "loopback.hpp"
#include "nue_legacy/host_sockets/resolver.hpp"
#include "resolver/ask.hpp"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace loopback;

TEST_CASE(at_once) {
    for (const Reach reach : {Reach::Machine, Reach::LocalNetwork, Reach::Internet}) {
        const auto number = look_up("192.168.7.8", reach);  // a number is no question, however far it is
        CHECK(number->done() && number->wait(0) && number->result().error == Error::None);
        CHECK(number->result().addresses.size() == 1 && number->result().addresses[0] == Address::ipv4(0xC0A80708));
        CHECK_STR(number->result().canonical.c_str(), "192.168.7.8");
        const auto six = look_up("2001:db8::1", reach);
        CHECK(six->done() && six->result().addresses.size() == 1 && text(six->result().addresses[0]) == "2001:db8::1");
        for (const char* n : {"localhost", "LocalHost", "localhost."}) {
            const auto here = look_up(n, reach);
            CHECK(here->done() && here->result().error == Error::None && here->result().addresses.size() == 2);
            CHECK(here->result().addresses[0] == Address::ipv4(kHere) && text(here->result().addresses[1]) == "::1");
            CHECK_STR(here->result().canonical.c_str(), "localhost");
        }
        const auto empty = look_up("", reach);
        CHECK(empty->done() && empty->result().error == Error::NameNotFound);
    }
    for (const Reach reach : {Reach::Machine, Reach::LocalNetwork}) for (const char* n : {"example.com", "localhosts", "1.2.3", "nas"}) {
        const auto away = look_up(n, reach);
        CHECK(away->done() && away->result().error == Error::NameNotFound && away->result().addresses.empty());
    }
    int calls = 0;
    look_up("localhost", Reach::Machine, [&](const Resolved& r) { calls += r.error == Error::None; });
    look_up("example.com", Reach::Machine, [&](const Resolved& r) { calls += r.error == Error::NameNotFound ? 10 : 0; });
    CHECK_EQ(calls, 11);
}

TEST_CASE(of_addresses) {
    const Resolved here = look_up_address(Address::ipv4(kHere, 80), Reach::Machine);
    CHECK(here.error == Error::None && here.canonical == "localhost" && here.addresses.size() == 1 && here.addresses[0] == Address::ipv4(kHere));
    CHECK(look_up_address(Address::ipv4(0x08080808), Reach::Machine).error == Error::NameNotFound);
    CHECK(look_up_address(Address::ipv4(0xC0A80101), Reach::LocalNetwork).error == Error::NameNotFound);
}

TEST_CASE(of_the_system) {                                   // "localhost" and numbers are in no need of a server
    const Resolved r = host::ask_system("localhost");
    CHECK(r.error == Error::None && !r.addresses.empty() && !r.canonical.empty());
    for (const Address& a : r.addresses) CHECK(a.is_loopback() && a.port == 0);
    for (size_t i = 0; i < r.addresses.size(); ++i) for (size_t k = 0; k < i; ++k) CHECK(!(r.addresses[i] == r.addresses[k]));
    const Resolved n = host::ask_system("127.0.0.1");
    CHECK(n.error == Error::None && n.addresses.size() == 1 && n.addresses[0] == Address::ipv4(kHere));
}

// A resolver that answers when the test says so.
struct Slow {
    struct State { std::mutex mutex; std::condition_variable changed; bool may = false; int asked = 0, left = 0; };
    std::shared_ptr<State> s = std::make_shared<State>();
    host::Ask ask() {
        return [s = s](const std::string& name) {
            std::unique_lock lock(s->mutex);
            ++s->asked;
            s->changed.notify_all();
            s->changed.wait(lock, [&] { return s->may; });
            ++s->left;
            s->changed.notify_all();
            return Resolved{Error::None, name + ".", {Address::ipv4(0x01020304)}};
        };
    }
    void answer() { std::lock_guard lock(s->mutex); s->may = true; s->changed.notify_all(); }
    bool wait(int State::* what) { std::unique_lock lock(s->mutex); return s->changed.wait_for(lock, std::chrono::milliseconds(kLong), [&] { return (*s).*what > 0; }); }
};

TEST_CASE(waiting) {
    Slow slow;
    std::atomic<int> calls{0};
    std::thread::id where;
    const auto l = host::look_up_with(slow.ask(), "name", [&](const Resolved& r) { where = std::this_thread::get_id(); calls += r.canonical == "name." ? 1 : 100; });
    CHECK(slow.wait(&Slow::State::asked));
    const Watch watch;
    CHECK(!l->done() && !l->wait(30));
    CHECK(watch() >= 29);
    CHECK_EQ(calls.load(), 0);
    slow.answer();
    CHECK(l->wait(kLong) && l->done());
    CHECK(l->result().error == Error::None && l->result().addresses.size() == 1 && l->result().addresses[0].ipv4() == 0x01020304);
    for (const Watch w; !calls && w() < kLong;) std::this_thread::yield();
    CHECK_EQ(calls.load(), 1);
    CHECK(where != std::this_thread::get_id());
}

TEST_CASE(forgotten) {
    Slow slow;
    std::atomic<int> calls{0};
    auto l = host::look_up_with(slow.ask(), "name", [&](const Resolved&) { ++calls; });
    CHECK(slow.wait(&Slow::State::asked));
    const Watch watch;
    l.reset();                                              // while the question runs
    CHECK(watch() < 2000);
    slow.answer();
    CHECK(slow.wait(&Slow::State::left));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK_EQ(calls.load(), 0);
}

TEST_CASE(let_go_while_told) {
    // Whoever destroys the Lookup while `then` runs waits for its end, because `then` may use what goes next...
    std::atomic<int> stage{0};
    Slow quick;
    quick.answer();
    auto l = host::look_up_with(quick.ask(), "name", [&](const Resolved&) { stage = 1; std::this_thread::sleep_for(std::chrono::milliseconds(80)); stage = 2; });
    for (const Watch w; !stage && w() < kLong;) std::this_thread::yield();
    CHECK(stage >= 1);
    l.reset();
    CHECK_EQ(stage.load(), 2);
    // ... but `then` itself may do it.
    std::unique_ptr<Lookup> own;
    std::atomic<bool> set{false}, gone{false};
    own = host::look_up_with(quick.ask(), "name", [&](const Resolved&) { while (!set) std::this_thread::yield(); own.reset(); gone = true; });
    set = true;
    for (const Watch w; !gone && w() < kLong;) std::this_thread::yield();
    CHECK(gone.load());
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(at_once);
    RUN(of_addresses);
    RUN(of_the_system);
    RUN(waiting);
    RUN(forgotten);
    RUN(let_go_while_told);
TEST_MAIN_END
