// The kernel's time, 100 ns units since 1601-01-01, as a date and back. No time zone is involved, and none of the host's calendar functions.
#include "rtl/rtl.hpp"

namespace nue::legacy::xbox::system::rtl {
namespace {

struct TimeFields { int16_t Year, Month, Day, Hour, Minute, Second, Milliseconds, Weekday; };       // Weekday: 0 is Sunday
static_assert(sizeof(TimeFields) == 16);

constexpr uint32_t kMsPerDay = 86'400'000, kDaysPer400 = 146'097, kDaysPer100 = 36'524, kDaysPer4 = 1'461;

constexpr bool is_leap(uint32_t year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }
constexpr uint32_t days_of(uint32_t year, uint32_t month) {     // month from 0
    constexpr uint8_t kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return kDays[month] + (month == 1 && is_leap(year) ? 1 : 0);
}

// A time before 1601 has no date. The kernel does not look: it counts the days without a sign and gives the hours of what is over without cutting them down to a day. A title
// that asks gets the same nonsense here, not a crash.
void RtlTimeToTimeFields(X86Context& ctx, Guest<int64_t> time, Guest<TimeFields> fields) {
    Kernel& k = Kernel::of(ctx);
    const int64_t ms = *k.ptr(time) / 10'000, whole = ms / int64_t(kMsPerDay);
    const uint32_t rest = uint32_t(ms - whole * int64_t(kMsPerDay));
    uint32_t day = uint32_t(whole);
    TimeFields f;
    f.Weekday = int16_t((day + 1u) % 7);                        // the first day was a Monday
    uint32_t year = 1601 + day / kDaysPer400 * 400;
    day %= kDaysPer400;
    const uint32_t centuries = day / kDaysPer100 < 3 ? day / kDaysPer100 : 3;       // the last day of 400 years belongs to the fourth century
    year += centuries * 100;
    day -= centuries * kDaysPer100;
    year += day / kDaysPer4 * 4;
    day %= kDaysPer4;
    const uint32_t years = day / 365 < 3 ? day / 365 : 3;       // and that of a leap year to that year
    year += years;
    day -= years * 365;
    uint32_t month = 0;
    while (day >= days_of(year, month)) day -= days_of(year, month++);
    f.Year = int16_t(year);
    f.Month = int16_t(month + 1);
    f.Day = int16_t(day + 1);
    f.Hour = int16_t(rest / 3'600'000);
    f.Minute = int16_t(rest / 60'000 % 60);
    f.Second = int16_t(rest / 1'000 % 60);
    f.Milliseconds = int16_t(rest % 1'000);
    *k.ptr(fields) = f;
}

// Weekday is not looked at. The year has no upper limit: past 30828 the result begins again at the other end of the 64 bits, and the answer is still "yes".
uint8_t RtlTimeFieldsToTime(X86Context& ctx, Guest<TimeFields> fields, Guest<int64_t> time) {
    Kernel& k = Kernel::of(ctx);
    const TimeFields f = *k.ptr(fields);
    if (f.Year < 1601 || f.Month < 1 || f.Month > 12 || f.Day < 1 || f.Day > int32_t(days_of(uint32_t(f.Year), uint32_t(f.Month - 1)))) return 0;
    if (f.Hour < 0 || f.Hour > 23 || f.Minute < 0 || f.Minute > 59 || f.Second < 0 || f.Second > 59 || f.Milliseconds < 0 || f.Milliseconds > 999) return 0;
    const uint32_t years = uint32_t(f.Year) - 1601;
    uint64_t days = years * 365u + years / 4 - years / 100 + years / 400 + uint32_t(f.Day - 1);
    for (uint32_t month = 0; month < uint32_t(f.Month - 1); ++month) days += days_of(uint32_t(f.Year), month);
    const uint32_t ms = uint32_t(f.Hour) * 3'600'000 + uint32_t(f.Minute) * 60'000 + uint32_t(f.Second) * 1'000 + uint32_t(f.Milliseconds);
    *k.ptr(time) = int64_t((days * kMsPerDay + ms) * 10'000u);
    return 1;
}
}  // namespace

void add_time_fields(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlTimeToTimeFields);
    NUE_XBOX_EXPORT(e, RtlTimeFieldsToTime);
}

}  // namespace nue::legacy::xbox::system::rtl
