// Controllers over NUE's gamepads (the ones of the null backend): the list, a reading of every control, vibration, and the events.
#include "title.hpp"

using namespace title;

namespace {
constexpr Guid kGamepad{0x082E402C, 0x07DF, 0x45E1, {0xA5, 0xAB, 0xA3, 0x12, 0x7A, 0xF1, 0x97, 0xB5}}, kWheel{0x646979CF, 0x6B71, 0x4E96, {0x8D, 0xF9, 0x59, 0xE3, 0x98, 0xD7, 0x42, 0x0C}};
bool near(float a, float b) { return a > b - 0.001f && a < b + 0.001f; }
}  // namespace

int main() {
    nue_test::Engine engine;
    configure({});
    add_builtin_libraries();
    nue_gamepad_id first = 0, second = 0;
    CHECK_EQ(nue_null_add_gamepad("One that was there", NUE_PAD_TYPE_XBOX360, &first), NUE_OK);
    nue_pump_events();
    xbox::add_xbox();
    X64Context& c = current();
    const GuestRef statics = factory(c, u"Windows.Xbox.Input.Controller", {0x7400624F, 0x144B, 0x47FC, {0x9F, 0x3B, 0x1D, 0xCA, 0xFB, 0x48, 0x28, 0x73}});
    const GuestRef users = factory(c, u"Windows.Xbox.System.User", {0xB4F23A93, 0x7FC6, 0x4A50, {0xB1, 0x53, 0x95, 0x00, 0x16, 0x38, 0x9E, 0x50}});
    const GuestRef user = object(c, object(c, users.get(), 9).get(), 6, 0);
    const auto count = [&] { return value<uint32_t>(c, object(c, statics.get(), 6).get(), 7); };
    CHECK_EQ(count(), 1u);
    const GuestRef pad = object(c, object(c, statics.get(), 6).get(), 6, 0);
    CHECK(value<uint64_t>(c, pad.get(), 6) == first);
    CHECK(same(string(c, pad.get(), 7), "Windows.Xbox.Input.Gamepad"));
    CHECK(object(c, pad.get(), 8).get() == user.get());
    void* wheel = nullptr;
    CHECK(query_interface(c, pad.get(), kWheel, &wheel) == E_NoInterface && !wheel);
    const GuestRef gamepad = as(c, pad.get(), kGamepad);

    // Each button alone, and which place of the reading says it.
    constexpr struct { nue_gamepad_button button; unsigned slot; } kButtons[] = {{NUE_PAD_DPAD_UP, 8}, {NUE_PAD_DPAD_DOWN, 9}, {NUE_PAD_DPAD_LEFT, 10}, {NUE_PAD_DPAD_RIGHT, 11}, {NUE_PAD_START, 12}, {NUE_PAD_BACK, 13},
        {NUE_PAD_LEFT_STICK, 14}, {NUE_PAD_RIGHT_STICK, 15}, {NUE_PAD_LEFT_SHOULDER, 16}, {NUE_PAD_RIGHT_SHOULDER, 17}, {NUE_PAD_SOUTH, 18}, {NUE_PAD_EAST, 19}, {NUE_PAD_WEST, 20}, {NUE_PAD_NORTH, 21}};
    for (const auto& b : kButtons) {
        nue_null_set_gamepad_button(first, b.button, NUE_TRUE);
        nue_pump_events();
        const GuestRef reading = object(c, gamepad.get(), 7);
        for (const auto& other : kButtons) CHECK(value<bool>(c, reading.get(), other.slot) == (other.slot == b.slot));
        nue_null_set_gamepad_button(first, b.button, NUE_FALSE);
        nue_pump_events();
        CHECK(value<bool>(c, reading.get(), b.slot));                                           // a reading does not change
    }
    constexpr struct { nue_gamepad_axis axis; int16_t raw; unsigned slot; float seen; } kAxes[] = {{NUE_PAD_AXIS_LEFT_TRIGGER, 32767, 22, 1}, {NUE_PAD_AXIS_RIGHT_TRIGGER, 16384, 23, 0.5f},
        {NUE_PAD_AXIS_LEFTX, -32768, 24, -1}, {NUE_PAD_AXIS_LEFTY, -32768, 25, 1}, {NUE_PAD_AXIS_RIGHTX, 8192, 26, 0.25f}, {NUE_PAD_AXIS_RIGHTY, 32767, 27, -1}};
    for (const auto& a : kAxes) nue_null_set_gamepad_axis(first, a.axis, a.raw);
    nue_pump_events();
    {
        const GuestRef reading = object(c, gamepad.get(), 7);
        for (const auto& a : kAxes) CHECK(near(value<float>(c, reading.get(), a.slot), a.seen));
    }
    const float vibration[4] = {0.5f, 1.0f, 0, 2.0f};
    CHECK(method(c, gamepad.get(), 6, &vibration[0]) == S_Ok);

    std::mutex mutex;
    std::string story;
    const auto told = [&] { std::lock_guard lock(mutex); return story; };
    const auto say = [&](const std::string& s) { std::lock_guard lock(mutex); story += s; };
    const auto which = [&](X64Context& c, void* a) { return std::to_string(value<uint64_t>(c, object(c, a, 6).get(), 6) - first); };
    int64_t t[3] = {};
    const GuestRef added = handler([&](X64Context& c, void*, void* a) { say("added " + which(c, a) + ", "); return S_Ok; });
    const GuestRef removed = handler([&](X64Context& c, void*, void* a) { say("removed " + which(c, a) + ", "); return S_Ok; });
    const GuestRef paired = handler([&](X64Context& c, void*, void* a) { say("pad " + which(c, a) + (object(c, a, 7) ? " is a user's, " : " is nobody's, ")); return S_Ok; });
    CHECK(method(c, statics.get(), 7, added.get(), &t[0]) == S_Ok && method(c, statics.get(), 9, removed.get(), &t[1]) == S_Ok && method(c, statics.get(), 11, paired.get(), &t[2]) == S_Ok);
    CHECK_EQ(nue_null_add_gamepad("Another", NUE_PAD_TYPE_XBOXONE, &second), NUE_OK);
    nue_pump_events();
    const std::string two = std::to_string(second - first);
    std::string expected = "added " + two + ", pad " + two + " is a user's, ";
    CHECK(wait_for([&] { return told() == expected; }));
    CHECK_EQ(count(), 2u);
    nue_null_remove_gamepad(first);
    nue_pump_events();
    expected += "removed 0, ";
    CHECK(wait_for([&] { return told() == expected; }));
    CHECK_EQ(count(), 1u);
    {
        const GuestRef reading = object(c, gamepad.get(), 7);                                   // gone: at rest
        CHECK(value<float>(c, reading.get(), 22) == 0 && !value<bool>(c, reading.get(), 18));
    }
    xbox::set_user_present(false);
    expected += "pad " + two + " is nobody's, ";
    CHECK(same(told(), expected));
    CHECK(!object(c, pad.get(), 8));
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
