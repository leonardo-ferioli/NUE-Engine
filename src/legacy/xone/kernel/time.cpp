#include "kernel/api.hpp"

#include <chrono>
#include <ctime>

namespace nue::legacy::xone::kernel {
namespace {
constexpr int64_t kEpoch = 116444736000000000ll;            // 1 January 1601 to 1 January 1970, in 100 ns
constexpr int64_t kDay = 864000000000ll;
uint64_t value(const FileTime& t) { return uint64_t(t.high) << 32 | t.low; }
FileTime file_time(uint64_t v) { return {uint32_t(v), uint32_t(v >> 32)}; }

// Days since 1 January 1970 of a Gregorian date, and back (the usual arithmetic with years that start in March).
int64_t days_from_date(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned of_era = unsigned(y - era * 400), of_year = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + int64_t(of_era * 365 + of_era / 4 - of_era / 100 + of_year) - 719468;
}
void date_from_days(int64_t z, int64_t& y, unsigned& m, unsigned& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = unsigned(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y = int64_t(yoe) + era * 400 + (m <= 2);
}
unsigned month_days(unsigned y, unsigned m) {
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0) ? 29 : days[m - 1];
}
}  // namespace

Bool QueryPerformanceCounter(int64_t* out) { *out = int64_t(nue_time_counter()); return 1; }
Bool QueryPerformanceFrequency(int64_t* out) { *out = int64_t(nue_time_counter_frequency()); return 1; }
uint64_t GetTickCount64() { return uint64_t(nue_time_ns() / 1'000'000); }
uint32_t GetTickCount() { return uint32_t(GetTickCount64()); }

void GetSystemTimeAsFileTime(FileTime* out) {
    using Ticks = std::chrono::duration<int64_t, std::ratio<1, 10'000'000>>;        // since 1970
    *out = file_time(uint64_t(kEpoch + std::chrono::duration_cast<Ticks>(std::chrono::system_clock::now().time_since_epoch()).count()));
}
void GetSystemTime(SystemTime* out) { FileTime t; GetSystemTimeAsFileTime(&t); FileTimeToSystemTime(&t, out); }
Bool SystemTimeToFileTime(const SystemTime* in, FileTime* out) {
    const SystemTime& s = *in;
    if (s.year < 1601 || s.year > 30827 || s.month < 1 || s.month > 12 || s.day < 1 || s.day > month_days(s.year, s.month) || s.hour > 23 || s.minute > 59 || s.second > 59 || s.milliseconds > 999)
        return fail(ERROR_INVALID_PARAMETER_);
    const int64_t days = days_from_date(s.year, s.month, s.day) + 134774;
    *out = file_time(uint64_t(days * kDay + ((s.hour * 60ll + s.minute) * 60 + s.second) * 10'000'000 + s.milliseconds * 10'000ll));
    return 1;
}
Bool FileTimeToSystemTime(const FileTime* in, SystemTime* out) {
    const uint64_t v = value(*in);
    if (v >> 63) return fail(ERROR_INVALID_PARAMETER_);
    const int64_t days = int64_t(v / kDay), rest = int64_t(v % kDay);
    int64_t y; unsigned m, d;
    date_from_days(days - 134774, y, m, d);
    *out = {uint16_t(y), uint16_t(m), uint16_t((days + 1) % 7), uint16_t(d), uint16_t(rest / 36'000'000'000), uint16_t(rest / 600'000'000 % 60), uint16_t(rest / 10'000'000 % 60), uint16_t(rest / 10'000 % 1000)};
    return 1;
}
// Windows applies the difference that is in force now, not the one of the date it converts.
Bool FileTimeToLocalFileTime(const FileTime* in, FileTime* out) {
    const uint64_t v = value(*in);
    if (v >> 63) return fail(ERROR_INVALID_PARAMETER_);
    const std::time_t now = std::time(nullptr);
    std::tm utc{}, local{};
#if defined(_WIN32)
    gmtime_s(&utc, &now); localtime_s(&local, &now);
#else
    gmtime_r(&now, &utc); localtime_r(&now, &local);
#endif
    const int64_t days = days_from_date(local.tm_year + 1900, unsigned(local.tm_mon + 1), unsigned(local.tm_mday)) - days_from_date(utc.tm_year + 1900, unsigned(utc.tm_mon + 1), unsigned(utc.tm_mday));
    const int64_t seconds = days * 86400 + (local.tm_hour - utc.tm_hour) * 3600ll + (local.tm_min - utc.tm_min) * 60ll;
    *out = file_time(uint64_t(int64_t(v) + seconds * 10'000'000));
    return 1;
}
int32_t CompareFileTime(const FileTime* a, const FileTime* b) { const uint64_t x = value(*a), y = value(*b); return x < y ? -1 : x > y; }

}  // namespace nue::legacy::xone::kernel
