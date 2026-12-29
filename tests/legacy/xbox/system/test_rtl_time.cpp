// The kernel's time as a date and back. "console": from xbox_kernel_test_suite, which has it from one.
#include "test_core.hpp"

using namespace core_test;

struct Fields { int16_t year, month, day, hour, minute, second, milliseconds, weekday; };

static bool to_time(Console& c, const Fields& f, int64_t& out) {
    const uint32_t fields = c.memory(sizeof f), time = c.memory(8);
    *c.k.ptr<Fields>(fields) = f;
    const bool there = c.call("RtlTimeFieldsToTime", {fields, time}) & 0xFF;
    out = *c.k.ptr<int64_t>(time);
    return there;
}
static Fields to_fields(Console& c, int64_t t) {
    const uint32_t fields = c.memory(sizeof(Fields)), time = c.memory(8);
    *c.k.ptr<int64_t>(time) = t;
    c.call("RtlTimeToTimeFields", {time, fields});
    return *c.k.ptr<Fields>(fields);
}

TEST_CASE(limits) {
    struct Case { Fields f; bool good; int64_t time; };
    static constexpr Case kCases[] = {                      // console, all of them
        {{0, 0, 0, 0, 0, 0, 0, 0}, false, 0}, {{1600, 1, 1, 0, 0, 0, 0, 0}, false, 0}, {{1601, 1, 1, 0, 0, 0, 0, 0}, true, 0}, {{1601, 0, 1, 0, 0, 0, 0, 0}, false, 0},
        {{1601, 1, 0, 0, 0, 0, 0, 0}, false, 0}, {{1601, 1, 1, 0, 0, 0, 0, 20}, true, 0}, {{1601, 1, 32, 0, 0, 0, 0, 0}, false, 0}, {{1601, 1, 31, 0, 0, 0, 0, 0}, true, 25'920'000'000'000},
        {{1601, 1, 1, 24, 0, 0, 0, 0}, false, 0}, {{1601, 1, 1, 23, 0, 0, 0, 0}, true, 828'000'000'000}, {{1601, 1, 1, 0, 60, 0, 0, 0}, false, 0},
        {{1601, 1, 1, 0, 59, 0, 0, 0}, true, 35'400'000'000}, {{1601, 1, 1, 0, 0, 60, 0, 0}, false, 0}, {{1601, 1, 1, 0, 0, 59, 0, 0}, true, 590'000'000},
        {{1601, 1, 1, 0, 0, 0, 1000, 0}, false, 0}, {{1601, 1, 1, 0, 0, 0, 999, 0}, true, 9'990'000}, {{1603, 2, 29, 0, 0, 0, 0, 0}, false, 0},
        {{1603, 2, 28, 0, 0, 0, 0, 0}, true, 680'832'000'000'000}, {{1604, 2, 30, 0, 0, 0, 0, 0}, false, 0}, {{1604, 2, 29, 0, 0, 0, 0, 0}, true, 997'056'000'000'000},
        {{30828, 9, 14, 2, 48, 5, 477, 0}, true, 9'223'372'036'854'770'000}, {{30828, 9, 14, 2, 48, 5, 478, 0}, true, -9'223'372'036'854'771'616},
        // and these by the calendar
        {{1601, 13, 1, 0, 0, 0, 0, 0}, false, 0}, {{1601, 1, 1, -1, 0, 0, 0, 0}, false, 0}, {{1700, 2, 29, 0, 0, 0, 0, 0}, false, 0},
        {{2000, 2, 29, 0, 0, 0, 0, 0}, true, 125'962'560'000'000'000}, {{1970, 1, 1, 0, 0, 0, 0, 0}, true, 116'444'736'000'000'000},
        {{2001, 11, 15, 12, 34, 56, 789, 0}, true, 126'503'012'967'890'000},
    };
    Console c;
    for (const Case& x : kCases) {
        int64_t time = -1;
        const bool good = to_time(c, x.f, time);
        if (good != x.good || time != x.time) std::printf("  %d-%d-%d\n", int(x.f.year), int(x.f.month), int(x.f.day));
        CHECK_EQ(good, x.good);
        CHECK_EQ(time, x.time);
    }
}

TEST_CASE(dates) {
    Console c;
    const auto is = [&](int64_t t, Fields e) {
        const Fields f = to_fields(c, t);
        const bool same = std::memcmp(&f, &e, sizeof f) == 0;
        if (!same) std::printf("  it is %d-%d-%d %d:%d:%d.%d, day %d\n", int(f.year), int(f.month), int(f.day), int(f.hour), int(f.minute), int(f.second), int(f.milliseconds), int(f.weekday));
        return same;
    };
    CHECK(is(0, {1601, 1, 1, 0, 0, 0, 0, 1}));              // a Monday
    CHECK(is(9999, {1601, 1, 1, 0, 0, 0, 0, 1}));
    CHECK(is(126'503'012'967'890'000, {2001, 11, 15, 12, 34, 56, 789, 4}));
    CHECK(is(125'962'560'000'000'000, {2000, 2, 29, 0, 0, 0, 0, 2}));
    CHECK(is(125'962'560'000'000'000 - 1, {2000, 2, 28, 23, 59, 59, 999, 1}));
    CHECK(is(INT64_MAX, {30828, 9, 14, 2, 48, 5, 477, 4}));
    CHECK(is(-9'223'372'036'854'771'616, {650, 5, 10, 1190, 14, 41, 819, 2}));          // console: before 1601 there are no dates, only this
}

// Every day of 400 years, after which the calendar begins again, there and back.
TEST_CASE(every_day) {
    Console c;
    const uint32_t fields = c.memory(sizeof(Fields)), time = c.memory(8);
    Fields& f = *c.k.ptr<Fields>(fields);
    int64_t& t = *c.k.ptr<int64_t>(time);
    int year = 1601, month = 1, day = 1;
    unsigned wrong = 0;
    for (int64_t n = 0; n < 146'097; ++n) {
        const int64_t when = n * 864'000'000'000 + 455'959'990'000;                      // 12:39:55.999
        t = when;
        c.call("RtlTimeToTimeFields", {time, fields});
        wrong += f.year != year || f.month != month || f.day != day || f.weekday != (n + 1) % 7 || f.hour != 12 || f.minute != 39 || f.second != 55 || f.milliseconds != 999;
        t = 0;
        wrong += (c.call("RtlTimeFieldsToTime", {fields, time}) & 0xFF) != 1 || t != when;
        const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        const int days = month == 2 ? (leap ? 29 : 28) : month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
        if (++day > days) { day = 1; if (++month > 12) { month = 1; ++year; } }
    }
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(year, 2001);
}

TEST_MAIN_BEGIN
    RUN(limits);
    RUN(dates);
    RUN(every_day);
TEST_MAIN_END
