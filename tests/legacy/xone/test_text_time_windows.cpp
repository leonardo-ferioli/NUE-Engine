// Dates, clocks and text conversion against the real Windows.
#include "both.hpp"
#include <random>
using namespace both;

template <class S> void dates(Log& log) {
    std::mt19937_64 random(1);
    for (int i = 0; i < 3000; ++i) {
        uint64_t t = random() >> 1;
        if (i == 0) t = 0;
        if (i == 1) t = 1ull << 63;
        if (i == 2) t = (1ull << 63) - 1;
        layer::SystemTime s{};
        const uint32_t e = failed<S>(S::FileTimeToSystemTime(&t, &s));
        uint64_t back = 0;
        const uint32_t e2 = e ? 0 : failed<S>(S::SystemTimeToFileTime(&s, &back));
        Line{log, "%llu: %u %u-%u-%u (%u) %u:%u:%u.%u, back %u %llu", (unsigned long long)t, e, s.year, s.month, s.day, s.day_of_week, s.hour, s.minute, s.second, s.milliseconds, e2, (unsigned long long)back};
    }
    for (const layer::SystemTime s : {layer::SystemTime{2023, 2, 0, 29, 0, 0, 0, 0}, {2024, 2, 0, 29, 0, 0, 0, 0}, {1900, 1, 0, 1, 0, 0, 0, 0}, {2024, 13, 0, 1, 0, 0, 0, 0}, {2024, 1, 0, 1, 24, 0, 0, 0}, {30827, 12, 0, 31, 23, 59, 59, 999}}) {
        uint64_t t = 0;
        Line{log, "%u-%u-%u: %u %llu", s.year, s.month, s.day, failed<S>(S::SystemTimeToFileTime(&s, &t)), (unsigned long long)t};
    }
    uint64_t t = 133500000000000000ull, local = 0, other = t + 1;
    Line{log, "local %u %llu", failed<S>(S::FileTimeToLocalFileTime(&t, &local)), (unsigned long long)local};
    Line{log, "order %d %d %d", (int)S::CompareFileTime(&t, &other), (int)S::CompareFileTime(&other, &t), (int)S::CompareFileTime(&t, &t)};
}

template <class S> void text(Log& log) {
    std::mt19937 random(2);
    const uint32_t pages[] = {65001, 1252, 0};
    for (int i = 0; i < 4000; ++i) {
        const uint32_t page = i < 3000 ? 65001 : pages[i % 3];
        char in[24];
        const int n = 1 + random() % 20;
        static const uint8_t interesting[] = {0xC2, 0xE0, 0xED, 0xEF, 0xF0, 0xF4, 0xF5, 0x80, 0x9F, 0xA0, 0xBF, 0xC0, 0xE2, 0x82, 0xAC, 'a'};
        for (int k = 0; k < n; ++k) in[k] = char(random() % 3 ? interesting[random() % 16] : random());
        char16_t out[64] = {};
        const uint32_t flags = page == 65001 && i % 2 ? 8 : 0;
        const int32_t r = int32_t(S::MultiByteToWideChar(page, flags, in, n, out, 64));
        const uint32_t e = r ? 0 : uint32_t(S::GetLastError());
        std::string hex;
        for (int k = 0; k < r; ++k) { char h[8]; std::snprintf(h, sizeof h, "%04x ", out[k]); hex += h; }
        Line{log, "%u/%u: %d %u %s", page, flags, r, e, hex.c_str()};
        Line{log, "needs %d", (int)S::MultiByteToWideChar(page, flags, in, n, nullptr, 0)};
    }
    for (int i = 0; i < 2000; ++i) {
        char16_t in[16];
        const int n = 1 + random() % 15;
        for (int k = 0; k < n; ++k) { const unsigned what = random() % 6; in[k] = char16_t(what == 0 ? 0xD800 + random() % 0x400 : what == 1 ? 0xDC00 + random() % 0x400 : what == 2 ? random() % 0x80 : what == 3 ? 0x80 + random() % 0x800 : random()); }
        char out[80] = {};
        const uint32_t flags = i % 2 ? 0x80 : 0;
        const int32_t r = int32_t(S::WideCharToMultiByte(65001, flags, in, n, out, 80, nullptr, nullptr));
        std::string hex;
        for (int k = 0; k < r; ++k) { char h[8]; std::snprintf(h, sizeof h, "%02x", uint8_t(out[k])); hex += h; }
        Line{log, "utf-8 %d %u %s", r, r ? 0 : (unsigned)S::GetLastError(), hex.c_str()};
    }
    for (int c = 1; c < 256; ++c) {                         // every character of 1252, there and back
        const char a = char(c);
        char16_t w = 0; char b = 0;
        S::MultiByteToWideChar(1252, 0, &a, 1, &w, 1);
        S::WideCharToMultiByte(1252, 0, &w, 1, &b, 1, nullptr, nullptr);
        Line{log, "%02x %04x %02x", c, w, uint8_t(b)};
    }
    int32_t used = 5; char out[8] = {}; char16_t wide[8];
    Line{log, "missing %d %s used %d", (int)S::WideCharToMultiByte(1252, 0, u"a\x4e00" u"b", -1, out, 8, "#", &used), out, used};
    Line{log, "small %d %u", (int)S::MultiByteToWideChar(65001, 0, "abcdef", -1, wide, 3), (unsigned)S::GetLastError()};
    Line{log, "small %d %u", (int)S::WideCharToMultiByte(65001, 0, u"abcdef", -1, out, 3, nullptr, nullptr), (unsigned)S::GetLastError()};
    Line{log, "empty %d %u", (int)S::MultiByteToWideChar(65001, 0, "", 0, wide, 3), (unsigned)S::GetLastError()};
    Line{log, "page %d %u", (int)S::MultiByteToWideChar(9999, 0, "a", 1, wide, 3), (unsigned)S::GetLastError()};
    Line{log, "flags %d %u", (int)S::MultiByteToWideChar(65001, 1, "a", 1, wide, 3), (unsigned)S::GetLastError()};
    for (const char16_t* name : {u"en-US", u"ES-es", u"en-us", u"en-gb", u"en-au", u"en-ca", u"en-nz", u"en-ie", u"en-za", u"en-in", u"en-sg", u"en-hk", u"en", u"es-es", u"es-mx", u"es-ar", u"es-co", u"es-cl", u"es-us", u"es", u"fr-fr", u"fr-ca", u"fr-be", u"fr-ch", u"fr", u"de-de", u"de-at", u"de-ch", u"de", u"it-it", u"it-ch", u"it", u"pt-br", u"pt-pt", u"pt", u"ja-jp", u"ja", u"ko-kr", u"ko", u"zh-cn", u"zh-tw", u"zh-hk", u"zh-sg", u"ru-ru", u"ru", u"pl-pl", u"pl", u"nl-nl", u"nl-be", u"nl", u"sv-se", u"sv", u"da-dk", u"da", u"nb-no", u"no", u"fi-fi", u"fi", u"cs-cz", u"cs", u"hu-hu", u"hu", u"el-gr", u"el", u"tr-tr", u"tr", u"sk-sk", u"sk", u"ar-ae", u"ar-sa", u"ar", u"he-il", u"he", u""})
        Line{log, "locale %s %x", layer::utf8(name).c_str(), (unsigned)S::LocaleNameToLCID(name, 0)};
}

TEST_CASE(clocks) {
    uint64_t a = 0, b = 0;
    layer::GetSystemTimeAsFileTime(reinterpret_cast<layer::FileTime*>(&a));
    b = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count()) * 10 + 116444736000000000ull;
    CHECK(b - a < 1000000 || a - b < 1000000);              // 0.1 s
    int64_t start, end, frequency;
    layer::QueryPerformanceFrequency(&frequency);
    layer::QueryPerformanceCounter(&start);
    const uint64_t cycles = rdtsc();
    const uint64_t tick = layer::GetTickCount64();
    layer::Sleep(50);
    layer::QueryPerformanceCounter(&end);
    const double ms = double(end - start) * 1000 / double(frequency), other = double(rdtsc() - cycles) / 1.75e6;
    CHECK(ms > 45 && ms < 1000 && other > 45 && other < ms + 20);
    CHECK(layer::GetTickCount64() - tick >= 40);
    int x = 5;
    CHECK(layer::DecodePointer(layer::EncodePointer(uint64_t(&x))) == uint64_t(&x) && layer::EncodePointer(uint64_t(&x)) != uint64_t(&x));
}

TEST_MAIN_BEGIN
    COMPARE(dates);
    COMPARE(text);
    RUN(clocks);
TEST_MAIN_END
