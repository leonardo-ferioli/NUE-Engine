// msvcr110 of the layer against the library itself, when this Windows has it (Visual C++ 2012's redistributable): the same calls, through the guest's calling
// convention on our side. Skipped without it.
#include "dll.hpp"

#include <chrono>
#include <cmath>
#include <random>
using namespace both;

static int g_invalid;
static void bad_parameter(const void*, const void*, const void*, uint32_t, uint64_t) { ++g_invalid; }

template <class S> int& errno_of() { return *S::template call<int*>("_errno"); }
#undef COMPARE
#define COMPARE(name) compare_crt(#name, []<class S>(Log& log) { name<S>(log); })
// The library converts with 80 bits: now and then its 17th digit, or the last bit it reads, is not the nearest one. The layer's is.
static bool last_digit(const std::string& a, const std::string& b) {
    if (a.compare(0, 5, "atof(") == 0) { const uint64_t x = std::strtoull(a.c_str() + a.rfind(' '), nullptr, 16), y = std::strtoull(b.c_str() + b.rfind(' '), nullptr, 16); return x - y + 1 <= 2; }
#if !defined(_WIN32)
    if (const size_t p = a.find(") "); p != std::string::npos && a.compare(0, p, b, 0, p) == 0 && a.find('(') < p && a.find(" -> ") == std::string::npos) {      // sin(x) and so on are the host's
        const double x = std::strtod(a.c_str() + p + 2, nullptr), y = std::strtod(b.c_str() + p + 2, nullptr);
        return std::abs(x - y) <= std::abs(x) * (a.find("f(") < p ? 1.1e-4 : 1.1e-12);
    }
#endif
    if (a.find(" of ") == std::string::npos) return false;
    const double x = std::strtod(a.c_str() + a.rfind(' '), nullptr), y = std::strtod(b.c_str() + b.rfind(' '), nullptr);
    return a.size() == b.size() && std::abs(x - y) <= std::abs(x) * 1.2e-16;
}
template <class Run> void compare_crt(const char* name, Run run) {
    if (const char* only = std::getenv("NUE_XONE_ONLY"); only && std::strcmp(only, name)) return;
    Log a, b;
    a.live = b.live = std::getenv("NUE_XONE_LIVE") != nullptr;
    g_invalid = 0; run.template operator()<Ours>(a);
    g_invalid = 0; other_side<Theirs>(name, run, b);
    int different = 0, known = 0;
    for (size_t i = 0; i < std::min(a.lines.size(), b.lines.size()); ++i) {
        ++nue_test::checks();
        if (a.lines[i] != b.lines[i] && last_digit(a.lines[i], b.lines[i])) { ++known; continue; }
        if (a.lines[i] != b.lines[i] && ++different <= 25) std::printf("  FAIL %s %zu:\n    layer:   %s\n    library: %s\n", name, i, a.lines[i].c_str(), b.lines[i].c_str());
    }
    if (a.lines.size() != b.lines.size()) ++different;
    nue_test::failures() += different;
    std::printf("[ test] %s: %zu results, %d different, %d in the last digit\n", name, a.lines.size(), different, known);
}
static std::string shown(const char* s, size_t n) { std::string r; for (size_t i = 0; i < n; ++i) { char t[8]; if (s[i] >= 32 && s[i] < 127) r += s[i]; else { std::snprintf(t, sizeof t, "<%02x>", uint8_t(s[i])); r += t; } } return r; }
static std::string shown(const char16_t* s, size_t n) { std::string r; for (size_t i = 0; i < n; ++i) { char t[8]; if (s[i] >= 32 && s[i] < 127) r += char(s[i]); else { std::snprintf(t, sizeof t, "<%04x>", s[i]); r += t; } } return r; }
template <class C> static size_t len(const C* s, size_t limit) { size_t n = 0; while (n < limit && s[n]) ++n; return n; }

template <class S> void print_one(Log& log, const char* f, auto... values) {
    char narrow[600];
    char16_t wide[600];
    std::memset(narrow, 'z', sizeof narrow);
    for (auto& c : wide) c = 'z';
    errno_of<S>() = 0;
    g_invalid = 0;
    const int r = S::template call<int>("sprintf_s", static_cast<char*>(narrow), uint64_t(500), f, values...);
    log("%s -> %d [%s] errno %d invalid %d", f, r, shown(narrow, len(narrow, 500)).c_str(), errno_of<S>(), g_invalid);
    const std::u16string wf = layer::utf16(f);
    g_invalid = 0;
    const int w = S::template call<int>("swprintf_s", static_cast<char16_t*>(wide), uint64_t(500), wf.c_str(), values...);
    log("wide %s -> %d [%s] invalid %d", f, w, shown(wide, len(wide, 500)).c_str(), g_invalid);
}
template <class S> void print_integers(Log& log) {
    for (const char* f : {"%d", "%5d|", "%-5d|", "%05d", "%+d", "% d", "%.3d", "%8.3d|", "%08.3d|", "%.0d|", "%u", "%x", "%#x", "%#X", "%08x", "%#010x", "%o", "%#o", "%i", "%hd", "%hu", "%hx", "%ld", "%lu", "%+5u", "%-#8o|", "%3c|", "%-3c|"})
        for (int v : {0, 1, -1, 65, 12345, -70000, 0x7FFFFFFF, int(0x80000000)}) print_one<S>(log, f, v);
    for (const char* f : {"%I64d", "%I64u", "%I64x", "%lld", "%llu", "%llX", "%Id", "%Iu", "%Ix", "%p", "%#p", "%20p|", "%-20p|", "%I32d", "%016I64X", "%#llx", "%d"})
        for (int64_t v : {int64_t(0), int64_t(-1), int64_t(0x123456789ABCDEF0), INT64_MIN, int64_t(42)}) print_one<S>(log, f, v);
    print_one<S>(log, "%*d|%-*d|%.*d", 6, 42, 6, 43, 4, 44);
    print_one<S>(log, "%*d|", -6, 42);
    print_one<S>(log, "%.*d|", -6, 42);
    print_one<S>(log, "100%% %d", 3);
    print_one<S>(log, "%y", 3); print_one<S>(log, "abc%", 3); print_one<S>(log, "%5", 3); print_one<S>(log, "%zd", 3); print_one<S>(log, "%hhd", 300); print_one<S>(log, "%Ly", 3); print_one<S>(log, "%n", 3);
}
template <class S> void print_text(Log& log) {
    for (const char* f : {"%s", "%10s|", "%-10s|", "%.2s|", "%.0s|", "%.20s|", "%010s|", "%hs", "[%5.1s]"}) for (const char* v : {"", "a", "hello", "a longer text", static_cast<const char*>(nullptr)}) {
        char out[200] = "";
        const int r = S::template call<int>("sprintf_s", static_cast<char*>(out), uint64_t(200), f, v);
        log("%s -> %d [%s]", f, r, out);
        char16_t wide[200] = u"";
        std::string g(f);
        if (const size_t at = g.find('s'); g.find('h') == std::string::npos) g[at] = 'S';
        const std::u16string wf = layer::utf16(g);
        const int w = S::template call<int>("swprintf_s", static_cast<char16_t*>(wide), uint64_t(200), wf.c_str(), v);
        log("wide %s -> %d [%s]", g.c_str(), w, shown(wide, len(wide, 200)).c_str());
    }
    for (const char* f : {"%S", "%ls", "%ws", "%8.3S|", "%-8ls|"}) for (const char16_t* v : {u"", u"wide", u"a\u00E9b", u"a\u4E00b", static_cast<const char16_t*>(nullptr)}) {
        char out[200] = "";
        const int r = S::template call<int>("sprintf_s", static_cast<char*>(out), uint64_t(200), f, v);
        log("%s -> %d [%s]", f, r, shown(out, len(out, 200)).c_str());
        if (f[1] == 'S' || std::strchr(f, 'S')) continue;
        char16_t wide[200] = u"";
        const std::u16string wf = layer::utf16(f);
        const int w = S::template call<int>("swprintf_s", static_cast<char16_t*>(wide), uint64_t(200), wf.c_str(), v);
        log("wide %s -> %d [%s]", f, w, shown(wide, len(wide, 200)).c_str());
    }
    for (int v : {65, 0, 0xE9, 0x141}) { print_one<S>(log, "[%c]", v); print_one<S>(log, "[%C]", v); print_one<S>(log, "[%lc]", v); print_one<S>(log, "[%hc]", v); }
}
template <class S> void print_reals(Log& log) {
    const double specials[] = {0.0, -0.0, 1.0, -1.5, 0.1, 123456.789, 1e100, 1e-100, 5e-324, 1.7976931348623157e308, 9.9999999, 0.00001234, 0.5, 2.5, 1e15, 1e16, 123456789012345678.0, 999999.5, double(INFINITY), -double(INFINITY), double(NAN), -double(NAN)};
    for (const char* f : {"%f", "%e", "%g", "%G", "%E", "%.0f", "%.1f", "%.2f", "%.3e", "%.0e", "%#.0f", "%#g", "%#.0e", "%10.3f|", "%-10.3f|", "%010.3f|", "%+.2f", "% .2f", "%.10g", "%.17g", "%.20f", "%.25e", "%g", "%.0g", "%a", "%.3a", "%A", "%.20a", "%lf", "%Lf"})
        for (double v : specials) print_one<S>(log, f, v);
    std::mt19937_64 random(1);
    char out[512];
    for (int i = 0; i < 30000; ++i) {
        const uint64_t bits = random();
        double v;
        if (i % 3 == 0) std::memcpy(&v, &bits, 8); else if (i % 3 == 1) v = double(int64_t(bits) >> 34) / 1000.0; else v = double(float(double(bits) / 1e19 * 5000.0));
        const char* f = std::vector<const char*>{"%f", "%.2f", "%g", "%.9g", "%.17g", "%e", "%.1f", "%.3f"}[i % 8];
        const int r = S::template call<int>("_snprintf", static_cast<char*>(out), uint64_t(500), f, v);
        log("%s of %016llx -> %d %s", f, (unsigned long long)std::bit_cast<uint64_t>(v), r, out);
    }
}
template <class S> void print_limits(Log& log) {
    for (uint64_t size : {uint64_t(1), uint64_t(3), uint64_t(5), uint64_t(6), uint64_t(20)}) {
        char out[32];
        const auto show = [&](const char* name, int r) { log("%s size %d -> %d [%s] errno %d invalid %d", name, int(size), r, shown(out, 12).c_str(), errno_of<S>(), g_invalid); std::memset(out, 'z', 32); errno_of<S>() = 0; };
        std::memset(out, 'z', 32);
        errno_of<S>() = 0;
        show("_snprintf", S::template call<int>("_snprintf", static_cast<char*>(out), size, "%s", "hello"));
        show("sprintf_s", S::template call<int>("sprintf_s", static_cast<char*>(out), size, "%s", "hello"));
        for (uint64_t count : {uint64_t(0), uint64_t(2), uint64_t(5), uint64_t(6), ~uint64_t(0)}) show("_snprintf_s", S::template call<int>("_snprintf_s", static_cast<char*>(out), size, count, "%s", "hello"));
        const uint64_t list[] = {reinterpret_cast<uint64_t>("hello")};
        show("_vsnprintf", S::template call<int>("_vsnprintf", static_cast<char*>(out), size, "%s", static_cast<const uint64_t*>(list)));
        show("vsprintf_s", S::template call<int>("vsprintf_s", static_cast<char*>(out), size, "%s", static_cast<const uint64_t*>(list)));
        show("_vsnprintf_s", S::template call<int>("_vsnprintf_s", static_cast<char*>(out), size, ~0ull, "%s", static_cast<const uint64_t*>(list)));
        char16_t wide[32];
        for (auto& c : wide) c = 'z';
        const int r = S::template call<int>("_vswprintf_c_l", static_cast<char16_t*>(wide), size, u"%S", uint64_t(0), static_cast<const uint64_t*>(list));
        log("_vswprintf_c_l %d -> %d [%s]", int(size), r, shown(wide, r < 0 ? 0 : 12).c_str());
    }
    char out[40] = "zzzzzzzz";
    log("null text %d", S::template call<int>("sprintf_s", static_cast<char*>(out), uint64_t(8), uint64_t(0))); log("%s invalid %d", shown(out, 8).c_str(), g_invalid);
    log("count only %d", S::template call<int>("_snprintf", uint64_t(0), uint64_t(0), "%d", 1234));
    log("sprintf %d", S::template call<int>("sprintf", static_cast<char*>(out), "%d-%s", 1234, "x")); log("%s", out);
}

template <class S> void numbers(Log& log) {
    const char* texts[] = {"", " ", "0", "12", " -12abc", "+7", "0x1F", "0X", "0xg", "077", "08", "2147483647", "2147483648", "-2147483648", "-2147483649", "4294967295", "4294967296", "-1", "9223372036854775807", "9223372036854775808",
        "-9223372036854775809", "18446744073709551615", "18446744073709551616", "zz", "  \t\n5", "--5", "1e5", "99999999999999999999999", "-0", "- 5"};
    for (const char* t : texts) {
        const std::u16string w = layer::utf16(t);
        for (int base : {0, 10, 16, 8, 2, 36}) {
            const char* end = nullptr;
            const char16_t* wend = nullptr;
            const auto line = [&](const char* name, long long v) { log("%s(\"%s\", %d) = %lld to %d errno %d", name, t, base, v, int(end - t), errno_of<S>()); errno_of<S>() = 0; };
            line("strtol", S::template call<int32_t>("strtol", t, &end, base)); line("strtoul", S::template call<uint32_t>("strtoul", t, &end, base));
            line("_strtoi64", S::template call<int64_t>("_strtoi64", t, &end, base)); line("_strtoui64", (long long)S::template call<uint64_t>("_strtoui64", t, &end, base));
            const int32_t wide = S::template call<int32_t>("wcstol", w.c_str(), &wend, base);
            log("wcstol %d to %d", wide, int(wend - w.c_str()));
            log("_wcstoui64 %llu", S::template call<uint64_t>("_wcstoui64", w.c_str(), &wend, base));
        }
        errno_of<S>() = 0;
        log("atoi(\"%s\") %d %d %lld %d %d errno %d", t, S::template call<int>("atoi", t), S::template call<int>("atol", t), S::template call<int64_t>("_atoi64", t), S::template call<int>("_wtoi", w.c_str()), S::template call<int>("_wtol", w.c_str()), errno_of<S>());
    }
    for (const char* t : {"", "1", "-1.5", "+.5", ".", "5.", "1e5", "1e", "1e+", "1d3", "1D-3x", "inf", "nan", "0x10", "1e400", "-1e400", "1e-400", "0e999", "  7.25 ", "123456789012345678901234567890", "0.1", "1.7976931348623157e308", "2.2250738585072011e-308", "4.9e-324", "- 1", "1.2.3"}) {
        const char* end = nullptr;
        errno_of<S>() = 0;
        const double v = S::template call<double>("strtod", t, &end);
        log("strtod(\"%s\") %016llx to %d errno %d", t, (unsigned long long)std::bit_cast<uint64_t>(v), int(end - t), errno_of<S>());
        log("atof(\"%s\") %a", t, S::template call<double>("atof", t));
    }
    std::mt19937_64 random(2);
    for (int i = 0; i < 20000; ++i) {
        char t[64];
        const double x = std::bit_cast<double>(random());
        const int digits = int(random() % (i % 2 ? 20 : 12));
        if (i % 2) std::snprintf(t, sizeof t, "%.*g", digits + 1, x); else std::snprintf(t, sizeof t, "%.*f", digits, double(int64_t(random()) >> 30) / 4096.0);
        if (!std::isfinite(x)) continue;
        log("atof(%s) %016llx", t, (unsigned long long)std::bit_cast<uint64_t>(S::template call<double>("atof", static_cast<const char*>(t))));
    }
    for (int64_t v : {int64_t(0), int64_t(-1), int64_t(255), INT64_MIN, int64_t(-2147483648), int64_t(1234567890123)}) for (int base : {2, 10, 16, 36}) {
        char t[80] = "";
        char16_t w[80] = u"";
        const auto line = [&](const char* name, int r) { log("%s(%lld, %d) %d %s errno %d", name, (long long)v, base, r, t, errno_of<S>()); errno_of<S>() = 0; t[0] = 0; };
        line("_itoa_s", S::template call<int>("_itoa_s", int32_t(v), static_cast<char*>(t), uint64_t(80), base)); line("_i64toa_s", S::template call<int>("_i64toa_s", v, static_cast<char*>(t), uint64_t(80), base));
        line("_ui64toa_s", S::template call<int>("_ui64toa_s", uint64_t(v), static_cast<char*>(t), uint64_t(80), base)); line("_itoa_s small", S::template call<int>("_itoa_s", int32_t(v), static_cast<char*>(t), uint64_t(4), base));
        S::template call<char*>("_itoa", int32_t(v), static_cast<char*>(t), base); log("_itoa %s", t);
        S::template call<int>("_itow_s", int32_t(v), static_cast<char16_t*>(w), uint64_t(80), base); log("_itow_s %s", shown(w, len(w, 80)).c_str());
        const int r = S::template call<int>("_ultow_s", uint32_t(v), static_cast<char16_t*>(w), uint64_t(80), base); log("_ultow_s %d %s", r, shown(w, len(w, 80)).c_str());
    }
    char t[8] = "zz";
    log("base 1: %d", S::template call<int>("_itoa_s", 5, static_cast<char*>(t), uint64_t(8), 1)); log("%s %d", t, g_invalid);
}

template <class S> void scanning(Log& log) {
    struct Case { const char *text, *format; };
    static constexpr Case cases[] = {{"12 34", "%d %d"}, {"12,34", "%d,%d"}, {"12 x", "%d %d"}, {"", "%d"}, {"  ", "%d"}, {"x", "%d"}, {"-5+6", "%d%d"}, {"0x1f 1f", "%x %x"}, {"0x1f 017 9", "%i %i %i"}, {"777 8", "%o %o"}, {"12345", "%2d%3d"},
        {"1 2 3", "%d %*d %d"}, {"a=5", "a=%d"}, {"a = 5", "a = %d"}, {"b=5", "a=%d"}, {"50%", "%d%%"}, {"12 34", "%d%n %d"}, {"4294967296 1", "%d %d"}, {"-1", "%u"}, {"0x", "%x"}, {"0", "%x"}, {"-", "%d"}, {"5-", "%d%d"}, {"12", "%d %d"}, {"12 ", "%d %d"}, {"+-5", "%d"}, {"1:2", "%d:%d:%d"}, {"12", "%d,"}};
    for (const auto& k : cases) {
        int v[4] = {-7, -7, -7, -7};
        const int r = S::template call<int>("sscanf", k.text, k.format, static_cast<int*>(v), static_cast<int*>(v + 1), static_cast<int*>(v + 2));
        log("sscanf(\"%s\", \"%s\") %d: %d %d %d", k.text, k.format, r, v[0], v[1], v[2]);
        int w[4] = {-7, -7, -7, -7};
        const std::u16string a = layer::utf16(k.text), b = layer::utf16(k.format);
        const int s = S::template call<int>("swscanf", a.c_str(), b.c_str(), static_cast<int*>(w), static_cast<int*>(w + 1), static_cast<int*>(w + 2));
        log("swscanf(\"%s\", \"%s\") %d: %d %d %d", k.text, k.format, s, w[0], w[1], w[2]);
    }
    static constexpr Case reals[] = {{"1.5 2.5", "%f %f"}, {"1.5,2", "%f,%f"}, {".5 5.", "%f %f"}, {"1e3 1e-3", "%f %f"}, {"1e 5", "%f %f"}, {"-1.25x", "%f%f"}, {"abc", "%f"}, {".", "%f"}, {"-", "%f"}, {"1.23456", "%3f%f"}, {"1e+", "%f"}, {"1 2", "%g %e"}, {"", "%f"}, {"1.0f 2.0f", "%f %f"}, {"1..5", "%f%f"}};
    for (const auto& k : reals) { float v[3] = {-7, -7, -7}; const int r = S::template call<int>("sscanf", k.text, k.format, static_cast<float*>(v), static_cast<float*>(v + 1)); log("sscanf(\"%s\", \"%s\") %d: %g %g", k.text, k.format, r, v[0], v[1]); }
    double d = -7;
    log("%d", S::template call<int>("sscanf", "0.1", "%lf", &d)); log("%a", d);
    int64_t q = -7;
    for (const char* f : {"%I64d", "%lld", "%I64x", "%I64u"}) { q = -7; const int r = S::template call<int>("sscanf", "123456789012", f, &q); log("%s %d %lld", f, r, (long long)q); }
    int16_t h[2] = {-7, -7};
    log("%d", S::template call<int>("sscanf", "70000", "%hd", static_cast<int16_t*>(h))); log("%d %d", h[0], h[1]);
    static constexpr Case texts[] = {{"hello world", "%s %s"}, {"hello", "%3s%s"}, {"key=value", "%[^=]=%s"}, {"abc123", "%[a-z]%[0-9]"}, {"abc]", "%[]a-c]"}, {"a-b", "%[a-]%s"}, {"   x", "%s"}, {"", "%s"}, {" x", "%c%c"}, {"xy", "%2c"}, {"x", "%2c"}, {"123", "%[a-z]"}, {"hello", "%*s"}, {"a b", "%*s %s"}, {"A1", "%[A-Z0-9]"},
        {"\"quoted\" rest", "\"%[^\"]\" %s"}, {"c-a", "%[c-a]"}};
    for (const auto& k : texts) {
        char a[32] = "######", b[32] = "######";
        const int r = S::template call<int>("sscanf", k.text, k.format, static_cast<char*>(a), static_cast<char*>(b));
        log("sscanf(\"%s\", \"%s\") %d: %s %s", k.text, k.format, r, shown(a, 8).c_str(), shown(b, 8).c_str());
        char16_t c[32] = u"######", e[32] = u"######";
        const std::u16string t = layer::utf16(k.text), f = layer::utf16(k.format);
        const int s = S::template call<int>("swscanf", t.c_str(), f.c_str(), static_cast<char16_t*>(c), static_cast<char16_t*>(e));
        log("swscanf(\"%s\", \"%s\") %d: %s %s", k.text, k.format, s, shown(c, 8).c_str(), shown(e, 8).c_str());
    }
    for (uint32_t size : {0u, 1u, 3u, 5u, 6u, 20u}) for (const char* f : {"%s", "%[a-z]", "%5c", "%c"}) {
        char a[32] = "######";
        int n = -7;
        errno_of<S>() = 0;
        const std::string g = std::string(f) + " %d";
        const int r = S::template call<int>("sscanf_s", "hello 5", g.c_str(), static_cast<char*>(a), size, &n);
        log("sscanf_s %s size %u: %d %s %d errno %d", g.c_str(), size, r, shown(a, 7).c_str(), n, errno_of<S>());
    }
    char16_t wide[16] = u"######";
    log("%d", S::template call<int>("sscanf", "wide", "%S", static_cast<char16_t*>(wide))); log("%s", shown(wide, 6).c_str());
    log("%d", S::template call<int>("_snwscanf_s", u"12345", uint64_t(3), u"%d", static_cast<int*>(reinterpret_cast<int*>(wide)))); log("%d", *reinterpret_cast<int*>(wide));
}

template <class S> void texts(Log& log) {
    const char* words[] = {"", "a", "A", "abc", "ABC", "abd", "ab", "\xE9", "a\xE9", "Zebra", "_", "[", "abcabc"};
    for (const char* a : words) for (const char* b : words) {
        const std::u16string wa = layer::utf16(a), wb = layer::utf16(b);
        log("%s %s: %d %d %d %d %d %d", a, b, S::template call<int>("strcmp", a, b), S::template call<int>("strncmp", a, b, uint64_t(2)), S::template call<int>("_stricmp", a, b), S::template call<int>("_strnicmp", a, b, uint64_t(2)),
            S::template call<int>("_wcsicmp", wa.c_str(), wb.c_str()), S::template call<int>("wcsncmp", wa.c_str(), wb.c_str(), uint64_t(3)));
        const char* p = S::template call<const char*>("strstr", a, b);
        const char16_t* w = S::template call<const char16_t*>("wcsstr", wa.c_str(), wb.c_str());
        log("strstr %d %d", p ? int(p - a) : -1, w ? int(w - wa.c_str()) : -1);
        const int m = S::template call<int>("memcmp", a, b, uint64_t(1));
        log("memcmp %d", m);
    }
    for (int ch = -1; ch < 256; ++ch) log("char %d: %x %x %x %x %x %d %d %x %x %x", ch, S::template call<int>("isalpha", ch) & 0x103, S::template call<int>("isspace", ch), S::template call<int>("isupper", ch), S::template call<int>("isxdigit", ch) & 0x80, S::template call<int>("isdigit", ch),
        S::template call<int>("tolower", ch), S::template call<int>("toupper", ch), S::template call<char16_t>("towlower", char16_t(ch)), S::template call<char16_t>("towupper", char16_t(ch)), S::template call<int>("iswspace", char16_t(ch)) & 8);
    std::string spaces;
    for (uint32_t ch = 256; ch < 0xFFFF; ++ch) if (S::template call<int>("iswspace", char16_t(ch)) & 8) spaces += " " + std::to_string(ch);
    log("spaces%s", spaces.c_str());
    const char* s = "hello";
    log("strchr %d %d %d", int(S::template call<const char*>("strchr", s, 'l') - s), int(S::template call<const char*>("strrchr", s, 'l') - s), int(S::template call<const char*>("strchr", s, 0) - s));
    log("strchr none %d", S::template call<const char*>("strchr", s, 'z') != nullptr); log("memchr %d", int(S::template call<const char*>("memchr", s, 'o', uint64_t(5)) - s));
}
template <class S> void copies(Log& log) {
    char d[16];
    const auto reset = [&] { std::memcpy(d, "ab\0zzzzzzzzzzzz", 16); errno_of<S>() = 0; g_invalid = 0; };
    const auto line = [&](const char* name, int size, int count, int r) { log("%s %d %d -> %d [%s] errno %d invalid %d", name, size, count, r, shown(d, r ? 1 : 8).c_str(), errno_of<S>(), g_invalid); reset(); };
    reset();
    char16_t w[16] = u"ab";
    for (int size : {0, 1, 2, 3, 4, 5, 6, 12}) {
        line("strcpy_s", size, 0, S::template call<int>("strcpy_s", static_cast<char*>(d), uint64_t(size), "xyz")); line("strcat_s", size, 0, S::template call<int>("strcat_s", static_cast<char*>(d), uint64_t(size), "xyz"));
        line("strcpy_s null", size, 0, S::template call<int>("strcpy_s", static_cast<char*>(d), uint64_t(size), uint64_t(0))); line("strcat_s null", size, 0, S::template call<int>("strcat_s", static_cast<char*>(d), uint64_t(size), uint64_t(0)));
        for (int64_t count : {0, 1, 2, 3, 4, -1}) {
            line("strncpy_s", size, int(count), S::template call<int>("strncpy_s", static_cast<char*>(d), uint64_t(size), "xyz", uint64_t(count)));
            line("strncpy_s null", size, int(count), S::template call<int>("strncpy_s", static_cast<char*>(d), uint64_t(size), uint64_t(0), uint64_t(count)));
            w[0] = 'q'; w[1] = 'q'; w[2] = 0;
            const int r = S::template call<int>("wcsncpy_s", static_cast<char16_t*>(w), uint64_t(size), u"xyz", uint64_t(count));
            log("wcsncpy_s %d [%s]", r, shown(w, r ? 1 : len(w, 5)).c_str());
            for (const char16_t* text : {u"xyz", u"", u"\u00E9z", u"x\u4E00"}) {
                uint64_t n = 99;
                const int k = S::template call<int>("wcstombs_s", &n, static_cast<char*>(d), uint64_t(size), text, uint64_t(count));
                log("wcstombs_s wrote %llu", (unsigned long long)n);
                line("wcstombs_s", size, int(count), k);
            }
        }
        line("memcpy_s", size, 4, S::template call<int>("memcpy_s", static_cast<char*>(d), uint64_t(size), "wxyz", uint64_t(4)));
    }
    uint64_t n = 99;
    log("measure %d", S::template call<int>("wcstombs_s", &n, uint64_t(0), uint64_t(0), u"four", uint64_t(0))); log("%llu", (unsigned long long)n);
    S::template call<char*>("strncpy", static_cast<char*>(d), "wx", uint64_t(5)); log("strncpy %s", shown(d, 8).c_str());
}
template <class S> void path_parts(Log& log) {
    for (const char* p : {"", "c:\\a\\b.txt", "a/b.c/d", "file", ".ext", "a.b.c", "c:file.x", "\\\\server\\share\\f.e", "dir\\", "x:", "a\\.b", "a.b\\c"}) {
        char a[4], b[256], c[256], d[256];
        S::template call<void>("_splitpath", p, static_cast<char*>(a), static_cast<char*>(b), static_cast<char*>(c), static_cast<char*>(d));
        log("%s: [%s] [%s] [%s] [%s]", p, a, b, c, d);
        a[0] = b[0] = c[0] = d[0] = 'z';
        a[1] = b[1] = c[1] = d[1] = 0;
        const int r = S::template call<int>("_splitpath_s", p, static_cast<char*>(a), uint64_t(3), static_cast<char*>(b), uint64_t(5), static_cast<char*>(c), uint64_t(5), uint64_t(0), uint64_t(0));
        log("safe %d [%s] [%s] [%s]", r, a, b, c);
        S::template call<void>("_splitpath", p, static_cast<char*>(a), static_cast<char*>(b), static_cast<char*>(c), static_cast<char*>(d));
        char out[300], small[8] = "zzz";
        S::template call<void>("_makepath", static_cast<char*>(out), static_cast<const char*>(a), static_cast<const char*>(b), static_cast<const char*>(c), static_cast<const char*>(d));
        const int k = S::template call<int>("_makepath_s", static_cast<char*>(small), uint64_t(8), static_cast<const char*>(a), static_cast<const char*>(b), static_cast<const char*>(c), static_cast<const char*>(d));
        log("made %s; %d %s", out, k, small);
    }
    char out[300];
    S::template call<void>("_makepath", static_cast<char*>(out), "d", "x/y", "n", "e"); log("%s", out);
    S::template call<void>("_makepath", static_cast<char*>(out), uint64_t(0), uint64_t(0), "n", uint64_t(0)); log("%s", out);
}
struct Item { int key, tag; };
static int by_key(const Item* a, const Item* b) { return a->key < b->key ? -1 : a->key > b->key; }
template <class S> void sorting(Log& log) {
    std::mt19937 random(3);
    for (int count : {0, 1, 2, 3, 7, 8, 9, 10, 50, 1000, 5000}) for (int range : {2, 10, 1000000}) for (int order : {0, 1, 2}) {
        std::vector<Item> v(size_t(count) + 1);
        for (int i = 0; i < count; ++i) v[size_t(i)] = {order == 0 ? int(random() % unsigned(range)) : order == 1 ? i % range : -i % range, i};
        const uint64_t f = S::template callback<&by_key>();
        S::template call<void>("qsort", v.data(), uint64_t(count), uint64_t(sizeof(Item)), f);
        uint32_t h = 0;
        for (int i = 0; i < count; ++i) h = h * 31 + uint32_t(v[size_t(i)].key) * 7 + uint32_t(v[size_t(i)].tag);
        log("sort %d %d %d: %08x", count, range, order, h);
        for (int k = 0; k < 12; ++k) { const Item key{int(random() % unsigned(range)), 0}; const Item* p = count ? S::template call<Item*>("bsearch", &key, v.data(), uint64_t(count), uint64_t(sizeof(Item)), f) : nullptr; log("search %d", p ? int(p - v.data()) : -1); }
    }
}
static double plain(double x) { return std::isnan(x) ? double(NAN) : x; }        // the sign of a NaN is the processor's: negative on x86, positive on ARM
template <class S> void calculations(Log& log) {
    std::mt19937_64 random(4);
    int worst = 0;
    for (const char* name : {"sin", "cos", "tan", "acos", "exp", "log", "log10", "sqrt", "sinh"}) for (int i = 0; i < 500; ++i) {
        const double x = double(random() >> 12) / double(1ull << 52) * (std::string_view(name) == "acos" ? 1 : 20);
        log("%s(%.17g) %.13g", name, x, S::template call<double>(name, x));
    }
    for (const char* name : {"acosf", "asinf", "atanf", "cosf", "expf", "log10f", "logf", "sinf", "tanf", "tanhf"}) for (int i = 0; i < 500; ++i) { const float x = float(random() >> 40) / float(1 << 24); log("%s(%.9g) %.5g", name, x, S::template call<float>(name, x)); }
    for (double x : {0.0, -0.0, 1.0, -1.0, 2.5, -7.25, 1e300, double(INFINITY), -double(INFINITY), double(NAN)}) {
        log("%g: %d %d", x, S::template call<int>("_finite", x) != 0, S::template call<int>("_isnan", x) != 0);
        log("ldexp %g %g", plain(S::template call<double>("ldexp", x, 5)), plain(S::template call<double>("ldexp", x, -2000)));
        for (double y : {0.0, 1.0, -2.0, 0.5, 3.0, 1e10}) { log("pow %.10g", plain(S::template call<double>("pow", x, y))); log("atan2 %.10g", plain(S::template call<double>("atan2", x, y))); if (std::isfinite(x) && y != 0) log("fmod %.17g", plain(S::template call<double>("fmod", x, y))); }
    }
    for (int a : {7, -7, 0, 2147483647}) for (int b : {2, -2, 3}) log("ldiv %llx", (unsigned long long)S::template call<uint64_t>("ldiv", a, b));
    (void)worst;
    S::template call<void>("srand", 42u);
    for (int i = 0; i < 20; ++i) log("rand %d", S::template call<int>("rand"));
}
template <class S> void time_and_memory(Log& log) {
    for (int64_t t : {int64_t(0), int64_t(86400), int64_t(1000000000), int64_t(1719835200), int64_t(32535215999), int64_t(-1)}) {
        int tm[9] = {};
        g_invalid = 0;
        const int r = S::template call<int>("_localtime64_s", static_cast<int*>(tm), &t);
        log("%lld: %d %d-%d-%d %d:%d:%d %d %d %d invalid %d", (long long)t, r, tm[5], tm[4], tm[3], tm[2], tm[1], tm[0], tm[6], tm[7], tm[8], g_invalid);
    }
    log("time %d", int(S::template call<int64_t>("_time64", uint64_t(0)) - int64_t(std::time(nullptr))) <= 1);
    for (const char* name : {"??2@YAPEAX_K@Z", "_malloc_crt"}) { void* m = S::template call<void*>(name, uint64_t(0)); log("%s %d", name, m != nullptr); S::template call<void>("??3@YAXPEAX@Z", m); }
    const auto before = std::chrono::steady_clock::now();
    S::template call<void>("?wait@Concurrency@@YAXI@Z", 30u);
    log("waited %d", std::chrono::steady_clock::now() - before >= std::chrono::milliseconds(28));
    auto* p = S::template call<uint8_t*>("calloc", uint64_t(10), uint64_t(7));
    log("aligned %d zero %d", int(uint64_t(p) & 15), p[69]);
    p[69] = 5;
    p = S::template call<uint8_t*>("realloc", p, uint64_t(100000));
    log("kept %d", p[69]);
    log("freed %d", S::template call<void*>("realloc", p, uint64_t(0)) == nullptr);
    log("overflow %d", S::template call<void*>("calloc", ~0ull / 2, uint64_t(3)) == nullptr);
    p = S::template call<uint8_t*>("malloc", uint64_t(0));
    log("empty %d", p != nullptr);
    S::template call<void>("free", p); S::template call<void>("free", uint64_t(0));
}

// ---- objects of this test's compiler, which are the same as the title's
struct A { virtual ~A() = default; int a = 1; };
struct B : A { int b = 2; };
struct C { virtual ~C() = default; int c = 3; };
struct D : B, C { int d = 4; };
struct V1 : virtual A { int v1 = 5; };
struct V2 : virtual A { int v2 = 6; };
struct W : V1, V2, C { int w = 7; };
struct P : private A, C { A* as_a() { return this; } };
struct E1 : A { int e = 8; }; struct E2 : A { int e = 9; };
struct F : E1, E2 {};
struct Other { virtual ~Other() = default; };
template <class S, class To, class From> void cast(Log& log, const char* name, From* p) {
    void* table = p;                                            // the part that has a table of functions, as the compiler finds it
    if constexpr (std::is_same_v<From, V1> || std::is_same_v<From, V2>) table = static_cast<A*>(p);
    const int delta = p ? int(static_cast<char*>(table) - reinterpret_cast<char*>(p)) : 0;
    void* r = S::template call<void*>("__RTDynamicCast", table, delta, &typeid(From), &typeid(To), 0);
    To* expected = dynamic_cast<To*>(p);
    log("%s: offset %d, right %d", name, r ? int(static_cast<char*>(r) - reinterpret_cast<char*>(p)) : -9999, r == static_cast<void*>(expected));
}
namespace outer { struct Inner { struct Deep { virtual ~Deep() = default; }; }; enum Kind { One }; class Same { public: class Same2 {}; }; }
#if defined(_WIN32)                                         // objects of this compiler: only here are they laid out as the title's. Elsewhere see title/cxx.cpp
template <class S> void types(Log& log) {
    D d; W w; P p; F f; B b;
#define CAST(To, from) cast<S, To>(log, #To " from " #from, from)
    A* da = &d; C* dc = &d; B* db = &d; A* wa = &w; V1* w1 = &w; V2* w2 = &w; C* wc = &w; A* pa = p.as_a(); C* pc = &p; E1* f1 = &f; E2* f2 = &f; A* fa = f1; A* ba = &b; A* none = nullptr;
    CAST(D, da); CAST(D, dc); CAST(D, db); CAST(B, dc); CAST(C, da); CAST(C, db); CAST(A, dc); CAST(A, db); CAST(Other, da);
    CAST(W, wa); CAST(V1, wa); CAST(V2, wa); CAST(V2, w1); CAST(V1, w2); CAST(W, w2); CAST(A, wc); CAST(V2, wc); CAST(C, wa); CAST(A, w1);
    CAST(P, pa); CAST(C, pa); CAST(A, pc); CAST(P, pc); CAST(E2, f1); CAST(E1, f2); CAST(F, fa); CAST(E1, fa); CAST(E2, fa); CAST(D, ba); CAST(C, ba); CAST(D, none);
    log("typeid %d %d %d", S::template call<const void*>("__RTtypeid", static_cast<void*>(da)) == &typeid(D), S::template call<const void*>("__RTtypeid", static_cast<void*>(wa)) == &typeid(W), S::template call<const void*>("__RTtypeid", static_cast<void*>(dc)) == &typeid(D));
    const std::type_info* all[] = {&typeid(A), &typeid(D), &typeid(outer::Inner), &typeid(outer::Inner::Deep), &typeid(int), &typeid(unsigned char), &typeid(bool), &typeid(int64_t), &typeid(outer::Kind), &typeid(double), &typeid(wchar_t), &typeid(outer::Same::Same2)};
    uint64_t node[2] = {};
    for (const auto* t : all) {
        alignas(16) uint8_t copy[128] = {};                     // the name found is kept in the object: each side gets its own
        std::memcpy(copy + 16, reinterpret_cast<const uint8_t*>(t) + 16, 100);
        log("name %s", S::template call<const char*>("?_name_internal_method@type_info@@QEBAPEBDPEAU__type_info_node@@@Z", static_cast<uint8_t*>(copy), static_cast<uint64_t*>(node)));
        for (const auto* u : all) log("%d %d %d", S::template call<bool>("??8type_info@@QEBA_NAEBV0@@Z", t, u), S::template call<bool>("??9type_info@@QEBA_NAEBV0@@Z", t, u), S::template call<int>("?before@type_info@@QEBA_NAEBV1@@Z", t, u) & 0xFF);
    }
}
#endif
template <class S> void exceptions(Log& log) {
    struct Raw { const uint64_t* vtable; const char* what; bool owned; } e{}, g{};
    const char* text = "a message";
    S::template call<void*>("??0exception@std@@QEAA@AEBQEBD@Z", &e, &text);
    log("%s copied %d owned %d", S::template call<const char*>("?what@exception@std@@UEBAPEBDXZ", &e), e.what != text, e.owned);
    S::template call<void*>("??0exception@std@@QEAA@AEBV01@@Z", &g, &e);
    log("%s own copy %d owned %d", g.what, g.what != e.what, g.owned);
    S::template call<void>("??1exception@std@@UEAA@XZ", &g); S::template call<void>("??1exception@std@@UEAA@XZ", &e);
    S::template call<void*>("??0exception@std@@QEAA@XZ", &e);
    log("%s owned %d", S::template call<const char*>("?what@exception@std@@UEBAPEBDXZ", &e), e.owned);
    S::template call<void*>("??0bad_cast@std@@QEAA@PEBD@Z", &e, "cast");
    log("%s type %d", e.what, int(S::template call<const char*>("__RTtypeid", static_cast<void*>(&e))[17]));
}

static std::string g_folder[2];
template <class S> void streams(Log& log) {
    const bool ours = std::is_same_v<S, Ours>;
    const std::string path = ours ? "T:\\s.txt" : g_folder[1] + "\\s.txt", missing = ours ? "T:\\none\\s.txt" : g_folder[1] + "\\none\\s.txt";
    char t[64];
    void* f = nullptr;
    Line{log, "missing %d errno %d", S::template call<void*>("fopen", missing.c_str(), "r") == nullptr, errno_of<S>()};
    Line{log, "fopen_s %d", S::template call<int>("fopen_s", &f, missing.c_str(), "rb")}; Line{log, "null %d", f == nullptr};
    f = S::template call<void*>("fopen", path.c_str(), "w");
    Line{log, "write %d", int(S::template call<uint64_t>("fwrite", "one\ntwo\n", uint64_t(1), uint64_t(8), f))}; Line{log, "print %d", S::template call<int>("fprintf", f, "%d-%s\n", 5, "x")};
    Line{log, "tell %d", S::template call<int>("ftell", f)}; Line{log, "close %d", S::template call<int>("fclose", f)};
    f = S::template call<void*>("fopen", path.c_str(), "rb");
    std::memset(t, 'z', 64);
    Line{log, "read %d %s", int(S::template call<uint64_t>("fread", static_cast<char*>(t), uint64_t(1), uint64_t(60), f)), shown(t, 20).c_str()}; Line{log, "eof %d", S::template call<int>("feof", f)}; S::template call<int>("fclose", f);
    f = S::template call<void*>("fopen", path.c_str(), "rt");
    for (int i = 0; i < 5; ++i) { std::memset(t, 0, 64); const bool good = S::template call<char*>("fgets", static_cast<char*>(t), i == 1 ? 3 : 60, f) != nullptr; Line{log, "gets %d %s tell %d eof %d", good, shown(t, 8).c_str(), S::template call<int>("ftell", f), S::template call<int>("feof", f)}; }
    Line{log, "seek %d", S::template call<int>("fseek", f, 5, 0)}; Line{log, "char %d", S::template call<int>("fgetc", f)}; Line{log, "bad seek %d errno %d", S::template call<int>("fseek", f, -50, 0), errno_of<S>()}; S::template call<int>("fclose", f);
    f = S::template call<void*>("fopen", path.c_str(), "a+b");
    S::template call<int>("fseek", f, 0, 0);
    Line{log, "first %d", S::template call<int>("fgetc", f)}; S::template call<int>("fseek", f, 0, 0); S::template call<int>("fputs", "end", f); Line{log, "at %d", S::template call<int>("ftell", f)}; S::template call<int>("fclose", f);
    f = S::template call<void*>("fopen", path.c_str(), "r+b");
    S::template call<int>("fseek", f, 2, 0); S::template call<int>("fputc", 'Q', f); S::template call<int>("fflush", f); S::template call<int>("fseek", f, -3, 2);
    std::memset(t, 0, 64);
    Line{log, "last %d %s", int(S::template call<uint64_t>("fread", static_cast<char*>(t), uint64_t(2), uint64_t(3), f)), t}; S::template call<int>("fclose", f);
}
template <class S> void files_seen(Log& log) {
    const std::string native = g_folder[std::is_same_v<S, Ours> ? 0 : 1] + "/s.txt";
    char t[64] = {};
    size_t n = 0;
    if (std::FILE* f = std::fopen(native.c_str(), "rb")) { n = std::fread(t, 1, 60, f); std::fclose(f); }
    log("%lu %s", (unsigned long)n, shown(t, n).c_str());
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!open_library("msvcr110.dll")) { std::printf("skipped: this Windows has no msvcr110.dll\n"); return 77; }
    Folders folders("crt");
    g_folder[0] = (folders.root / "layer" / "x").string(); g_folder[1] = (folders.root / "real" / "x").string();
    add_builtin_libraries();
    Ours::call<uint64_t>("_set_invalid_parameter_handler", Ours::callback<&bad_parameter>());
#if defined(_WIN32)
    Theirs::call<uint64_t>("_set_invalid_parameter_handler", Theirs::callback<&bad_parameter>());
#endif
    COMPARE(print_integers); COMPARE(print_text); COMPARE(print_reals); COMPARE(print_limits); COMPARE(numbers); COMPARE(scanning); COMPARE(texts); COMPARE(copies); COMPARE(path_parts); COMPARE(sorting);
    COMPARE(calculations); COMPARE(time_and_memory); COMPARE(exceptions); COMPARE(streams); COMPARE(files_seen);
#if defined(_WIN32)
    COMPARE(types);
#endif
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
