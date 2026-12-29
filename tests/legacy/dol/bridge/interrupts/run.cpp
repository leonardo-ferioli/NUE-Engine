// Interrupts that a recompiled program takes with handlers of its own: when, how often, and that the interrupted code notices nothing.
#include "guest.h"

#include "interrupts/places.hpp"
#include "machine/fakes.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {
ppc::Program g_program;
constexpr uint32_t kContext = 0x80020000;

// The register that the handler writes to acknowledge. `again`: how many times the line comes up in the same moment.
struct Video final : Device {
    explicit Video(InterruptLines& to) : lines(to) {}
    uint32_t read(uint32_t, uint32_t) override { return 0; }
    void write(uint32_t offset, uint32_t value, uint32_t bytes) override {
        good += offset == 0x30 && value == 1 && bytes == 2;
        lines.set(Interrupt::Video, false);
        if (again > 0) { --again; lines.set(Interrupt::Video, true); }
    }
    InterruptLines& lines;
    int good = 0, again = 0;
};

struct Game {
    std::unique_ptr<Guest> guest;
    Video video;
    explicit Game(bool real_time = false) : guest(make_guest(false, real_time)), video(guest->interrupts()) {
        CHECK_EQ(ppc::place(guest->arena(), g_program), NUE_OK);
        guest->add_module(guest_module);
        guest->bus().attach(0x0C002000, 0x100, video);
        guest->set_interrupt_mask(1u << uint32_t(Interrupt::Video));
        put(*guest, 0x80003040 + 4 * 24, at("on_video"));
        put(*guest, 0x80003000 + 4 * 8, at("on_decrementer"));
        put(*guest, 0x800000D4, kContext);
    }
    uint32_t at(const char* name) const {
        for (const ppc::FunctionSeed& f : g_program.functions) if (f.name == name) return f.address;
        std::printf("the guest has no function %s\n", name);
        std::exit(1);
    }
    template <class R = uint32_t, class... A> R call(const char* name, A... a) { return ppc::call750<R>(guest->context(), guest->base(), at(name), a...); }
    uint32_t noted(int what) { return get(*guest, kNotes + uint32_t(what)); }
    void raise() { guest->interrupts().set(Interrupt::Video, true); }
    void raise_every(uint64_t ticks) { guest->clock().after(ticks, [this, ticks] { raise(); raise_every(ticks); }); }
};

TEST_CASE(only_when_the_program_allows_it) {
    Game game;
    game.raise();
    game.call<void>("once");
    CHECK_EQ(game.noted(kCalls), 0u);
    CHECK_EQ(game.call("enable"), 0u);                          // taken inside: and the register that holds the answer is what it was
    CHECK(game.noted(kCalls) == 1 && game.noted(kNumber) == 24 && game.noted(kContextSeen) == kContext && game.video.good == 1);
    CHECK_EQ(game.noted(kMsrSeen) & 0x8000, 0u);
    CHECK_EQ(game.call("enable"), 1u);
    CHECK_EQ(game.noted(kCalls), 1u);
    game.raise();
    CHECK_EQ(game.noted(kCalls), 1u);
    game.call<void>("once");                                    // the first backward branch sees it
    CHECK(game.noted(kCalls) == 2 && game.noted(kStackSeen) < game.guest->context().r1.u32);
    CHECK_EQ(game.call("disable"), 1u);
    CHECK_EQ(game.call("disable"), 0u);
    game.raise();
    game.call<void>("mix", 1000u);
    CHECK_EQ(game.noted(kCalls), 2u);
}

TEST_CASE(a_loop_that_waits_for_the_handler) {
    Game game;
    game.call<void>("enable");
    game.guest->clock().at(10000, [&] { game.raise(); });
    CHECK_EQ(game.call("spin", kNotes + uint32_t(kFlag)), 1u);
    CHECK(game.guest->clock().now() >= 10000 && game.guest->clock().now() < 11000);

    Game real(true);
    real.call<void>("enable");
    const uint64_t wanted = real.guest->clock().now() + real.guest->clock().microseconds(5000);
    real.guest->clock().at(wanted, [&] { real.raise(); });
    CHECK_EQ(real.call("spin", kNotes + uint32_t(kFlag)), 1u);
    CHECK(real.guest->clock().now() >= wanted);
}

TEST_CASE(nothing_is_noticed) {
    Game game;
    const uint32_t mixed = game.call("mix", 5000u);
    const double summed = game.call<double>("sum", 5000u, 0.1);
    CHECK(mixed != game.call("mix", 5001u) && summed > 0);
    game.call<void>("enable");
    game.raise_every(10);                                       // at every look
    CHECK_EQ(game.call("mix", 5000u), mixed);
    const uint32_t calls = game.noted(kCalls);
    CHECK(calls >= 70);
    CHECK(game.call<double>("sum", 5000u, 0.1) == summed);
    CHECK(game.noted(kCalls) >= calls + 70);
    CHECK_EQ(game.noted(kDeepest), 1u);
}

TEST_CASE(never_one_inside_another) {
    Game game;
    game.call<void>("enable");
    game.video.again = 3;
    game.raise();
    game.call<void>("once");
    CHECK(game.noted(kCalls) == 4 && game.noted(kDeepest) == 1 && game.video.good == 4);
}

TEST_CASE(decrementer_of_the_program) {
    Game game;
    game.call<void>("enable");
    mtspr(*game.guest, 22, 3000);
    const uint64_t begin = game.guest->clock().now();
    CHECK_EQ(game.call("spin", kNotes + uint32_t(kTicks)), 1u);
    CHECK(game.noted(kNumber) == 8 && game.noted(kContextSeen) == kContext && game.noted(kCalls) == 0);
    CHECK(game.guest->clock().now() >= begin + 3001 && game.guest->clock().now() < begin + 3100);
}

TEST_CASE(end_of_a_loop_without_end) {
    Game game;
    game.guest->clock().at(5000, [&] { game.guest->stop(); });
    game.guest->context().r3.u64 = kNotes + uint32_t(kFlag);
    game.guest->start(game.at("spin"));
    CHECK(game.noted(kFlag) == 0 && game.guest->clock().now() >= 5000);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::string error;
    if (argc != 2 || !ppc::load(std::filesystem::path(argv[1]) / "program", g_program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    RUN(only_when_the_program_allows_it);
    RUN(a_loop_that_waits_for_the_handler);
    RUN(nothing_is_noticed);
    RUN(never_one_inside_another);
    RUN(decrementer_of_the_program);
    RUN(end_of_a_loop_without_end);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
