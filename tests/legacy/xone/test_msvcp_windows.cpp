// msvcp110 of the layer against the one that comes with Windows programs.
#include "thrown.hpp"
#include "nue_legacy/xone/com.hpp"

#include <cmath>
using namespace both;

namespace {
template <class S, class R, class... A> R method(void* object, unsigned slot, A... a) {
    const uint64_t f = (*static_cast<uint64_t**>(object))[slot];
    if constexpr (std::is_same_v<S, Ours>) return call_guest<R>(current(), f, object, a...); else return reinterpret_cast<R (*)(void*, A...)>(f)(object, a...);
}
template <class S, class T = void> T* data(const char* name) {
    if constexpr (std::is_same_v<S, Ours>) return reinterpret_cast<T*>(resolve_import(g_library, name, 0));
#if defined(_WIN32)
    else return reinterpret_cast<T*>(::GetProcAddress(g_real, name));
#else
    else return nullptr;
#endif
}
// The words of an object that the program can see: numbers as they are, pointers as "inside the object" or just "pointer". 0xCC: nobody wrote it.
std::string words(const void* object, size_t bytes, size_t step = 8) {
    std::string s;
    for (size_t i = 0; i < bytes; i += step) {
        uint64_t v = 0;
        std::memcpy(&v, static_cast<const uint8_t*>(object) + i, step);
        const uint64_t at = v - reinterpret_cast<uint64_t>(object);
        char t[40];
        if (step == 8 && at < bytes) std::snprintf(t, sizeof t, " [%x]", unsigned(at));
        else if (step == 8 && v > 0x10000 && (v >> 47) == 0) std::snprintf(t, sizeof t, " pointer");
        else std::snprintf(t, sizeof t, " %llx", static_cast<unsigned long long>(v));
        s += t;
    }
    return s;
}
#define OF_D "@DU?$char_traits@D@std@@@std@@"
#define OF_W "@_WU?$char_traits@_W@std@@@std@@"
#define BUFFER_D "PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@"
#define BUFFER_W "PEAV?$basic_streambuf@_WU?$char_traits@_W@std@@@1@"
template <class C> std::string name(const char* start, const char* narrow, const char* wide) { return std::string(start) + (sizeof(C) == 1 ? OF_D : OF_W) + (sizeof(C) == 1 ? narrow : wide); }
template <class C> std::string name(const char* start, const char* end) { return name<C>(start, end, end); }

// A stream over memory that is the program's: a basic_streambuf whose _Lock, _Unlock and sync are counted.
struct Counts { int lock, unlock, sync; } g_counts;
void count_lock(void*) { ++g_counts.lock; }
void count_unlock(void*) { ++g_counts.unlock; }
int32_t g_sync_result;
int32_t count_sync(void*) { ++g_counts.sync; return g_sync_result; }
template <class S, class C> struct Memory {
    alignas(16) uint8_t buffer[0x68];
    uint64_t table[16];
    C text[512];
    explicit Memory(size_t room = 512, const char* content = "") {
        S::template call<void*>(name<C>("??0?$basic_streambuf", "IEAA@XZ").c_str(), static_cast<void*>(buffer));
        uint64_t* old;
        std::memcpy(&old, buffer, 8);
        std::memcpy(table, old - 1, sizeof table);
        table[2] = S::template callback<&count_lock>(); table[3] = S::template callback<&count_unlock>(); table[14] = S::template callback<&count_sync>();
        uint64_t* mine = table + 1;
        std::memcpy(buffer, &mine, 8);
        std::memset(text, 0, sizeof text);
        size_t n = 0;
        for (; content[n]; ++n) text[n] = C(uint8_t(content[n]));
        if (n) S::template call<void>(name<C>("?setg@?$basic_streambuf", "IEAAXPEAD00@Z", "IEAAXPEA_W00@Z").c_str(), static_cast<void*>(buffer), static_cast<C*>(text), static_cast<C*>(text), static_cast<C*>(text + n));
        else S::template call<void>(name<C>("?setp@?$basic_streambuf", "IEAAXPEAD0@Z", "IEAAXPEA_W0@Z").c_str(), static_cast<void*>(buffer), static_cast<C*>(text), static_cast<C*>(text + room));
        g_counts = {};
    }
    ~Memory() { S::template call<void>(name<C>("??1?$basic_streambuf", "UEAA@XZ").c_str(), static_cast<void*>(buffer)); }
    std::string written() const { std::string s; for (const C* p = text; *p; ++p) s += uint32_t(*p) < 128 ? char(*p) : '?'; return s; }
    int left() const { int n; std::memcpy(&n, buffer + 0x48, 4); return n; }
};
struct Ios {                                                // what the program's inline functions read
    void* vtable; uint64_t standard; int32_t state, exceptions, flags, none; int64_t precision, width; void *slots, *callbacks, *locale, *buffer, *tie; uint32_t fill, end;
};
static_assert(sizeof(Ios) == 0x60);
template <class S, class C, bool Output> struct Stream {
    alignas(16) uint8_t raw[0x90];
    Ios* ios;
    explicit Stream(void* buffer) {
        std::memset(raw, 0xCC, sizeof raw);
        S::template call<void*>(name<C>(Output ? "??0?$basic_ostream" : "??0?$basic_istream", "QEAA@" BUFFER_D "_N@Z", "QEAA@" BUFFER_W "_N@Z").c_str(), static_cast<void*>(raw), buffer, false, 1);
        ios = reinterpret_cast<Ios*>(raw + (Output ? 0x10 : 0x18));
    }
    ~Stream() {
        S::template call<void>(name<C>(Output ? "??1?$basic_ostream" : "??1?$basic_istream", "UEAA@XZ").c_str(), static_cast<void*>(ios));
        S::template call<void>(name<C>("??1?$basic_ios", "UEAA@XZ").c_str(), static_cast<void*>(ios));
    }
};
}  // namespace

template <class S> void small(Log& log) {
    for (const char* f : {"?_Xbad_alloc@std@@YAXXZ", "?_Xbad_function_call@std@@YAXXZ"}) log("%s %s", f, thrown([&] { S::template call<void>(f); }).c_str());
    for (const char* f : {"?_Xlength_error@std@@YAXPEBD@Z", "?_Xout_of_range@std@@YAXPEBD@Z", "?_Xinvalid_argument@std@@YAXPEBD@Z", "?_Xoverflow_error@std@@YAXPEBD@Z"}) log("%s %s", f, thrown([&] { S::template call<void>(f, "a text"); }).c_str());
    for (int code = 0; code < 17; ++code) log("regex %d %s", code, thrown([&] { S::template call<void>("?_Xregex_error@std@@YAXW4error_type@regex_constants@1@@Z", code); }).c_str());
    const auto errors = [&](const char* f, int from, int to) { for (int i = from; i < to; ++i) if (const char* t = S::template call<const char*>(f, i)) log("%d %s", i, t); };
    errors("?_Syserror_map@std@@YAPEBDH@Z", -5, 300);
    errors("?_Winerror_map@std@@YAPEBDH@Z", -5, 2000);
    errors("?_Winerror_map@std@@YAPEBDH@Z", 9900, 11100);
    const uint32_t id = S::template call<uint32_t>("?_GetNextAsyncId@details@Concurrency@@YAIXZ");
    log("next %u", S::template call<uint32_t>("?_GetNextAsyncId@details@Concurrency@@YAIXZ") - id);
    log("uncaught %d", S::template call<bool>("?uncaught_exception@std@@YA_NXZ"));
    for (const double x : {0.5, 1.0, 2.5, 10.0, 100.5, 1e5}) log("lgamma %.6f", 1e-7 + S::template call<double>("?_XLgamma@std@@YANN@Z", x));
    log("infinity%s offset%s", words(data<S>("_FInf"), 4, 4).c_str(), words(data<S>("?_BADOFF@std@@3_JB"), 8, 4).c_str());

    uint64_t manipulator[2] = {};
    alignas(16) uint8_t base[0x60] = {};
    S::template call<void*>("?setw@std@@YA?AU?$_Smanip@_J@1@_J@Z", static_cast<uint64_t*>(manipulator), int64_t(7));
    if constexpr (std::is_same_v<S, Ours>) call_guest<void>(current(), manipulator[0], static_cast<uint8_t*>(base), manipulator[1]); else reinterpret_cast<void (*)(void*, int64_t)>(manipulator[0])(base, int64_t(manipulator[1]));
    S::template call<void*>("?setprecision@std@@YA?AU?$_Smanip@_J@1@_J@Z", static_cast<uint64_t*>(manipulator), int64_t(3));
    if constexpr (std::is_same_v<S, Ours>) call_guest<void>(current(), manipulator[0], static_cast<uint8_t*>(base), manipulator[1]); else reinterpret_cast<void (*)(void*, int64_t)>(manipulator[0])(base, int64_t(manipulator[1]));
    log("manipulated%s", words(base, sizeof base).c_str());

    uint64_t rules[2] = {1, 1};
    S::template call<void*>("_Getcoll", static_cast<uint64_t*>(rules));
    log("rules %x %d", uint32_t(rules[0]), rules[1] == 0);
    const char* texts[] = {"", "a", "ab", "b", "B", "\xE9", "a\x01"};
    for (const char* a : texts) for (const char* b : texts) {
        char16_t wide[2][4] = {};
        for (int i = 0; a[i]; ++i) wide[0][i] = uint8_t(a[i]);
        for (int i = 0; b[i]; ++i) wide[1][i] = uint8_t(b[i]);
        const size_t n = std::strlen(a), m = std::strlen(b);
        const int r = S::template call<int>("_Strcoll", a, a + n, b, b + m, static_cast<uint64_t*>(rules));
        const int w = S::template call<int>("_Wcscoll", static_cast<char16_t*>(wide[0]), static_cast<char16_t*>(wide[0] + n), static_cast<char16_t*>(wide[1]), static_cast<char16_t*>(wide[1] + m), static_cast<uint64_t*>(rules));
        log("collate %d %d", (r > 0) - (r < 0), (w > 0) - (w < 0));
    }
    for (const size_t room : {0, 2, 3, 8}) {
        char out[9] = "........";
        const uint64_t n = S::template call<uint64_t>("_Strxfrm", static_cast<char*>(out), static_cast<char*>(out + room), texts[1], texts[1] + 1, static_cast<uint64_t*>(rules));
        log("transform %llu %c", static_cast<unsigned long long>(n), out[0]);
    }
}

namespace {
struct QueueItems { std::atomic<int> moved, copied, taken, pages; };
QueueItems g_items;
struct QueuePage { QueuePage* next; uint64_t mask; int64_t items[32]; };
void move_item(void*, QueuePage* page, uint64_t i, int64_t* from) { ++g_items.moved; page->items[i] = *from; *from = -1; }
void copy_item(void*, QueuePage* page, uint64_t i, const int64_t* from) { ++g_items.copied; page->items[i] = *from; }
void take_item(void*, int64_t* out, QueuePage* page, uint64_t i) { ++g_items.taken; *out = page->items[i]; }
QueuePage* make_page(void*) { ++g_items.pages; return new QueuePage; }
void free_page(void*, QueuePage* page) { --g_items.pages; delete page; }
#define QUEUE(name) "@_Concurrent_queue_base_v4@details@Concurrency@@" name
}  // namespace
template <class S> void queue(Log& log) {
    for (const uint64_t size : {1, 8, 9, 16, 17, 32, 33, 64, 65, 128, 129, 5000}) {
        uint64_t q[6];
        std::memset(q, 0xCC, sizeof q);
        S::template call<void*>("??0_Concurrent_queue_base_v4@details@Concurrency@@IEAA@_K@Z", static_cast<uint64_t*>(q), size);
        log("queue%s", words(q, sizeof q).c_str());
        log("empty %d", S::template call<bool>("?_Internal_empty" QUEUE("IEBA_NXZ"), static_cast<uint64_t*>(q)));
        log("throws %s", thrown([&] { S::template call<void>("?_Internal_throw_exception" QUEUE("IEBAXXZ"), static_cast<uint64_t*>(q)); }).c_str());
        S::template call<void>("??1_Concurrent_queue_base_v4@details@Concurrency@@MEAA@XZ", static_cast<uint64_t*>(q));
    }
    uint64_t q[4];
    S::template call<void*>("??0_Concurrent_queue_base_v4@details@Concurrency@@IEAA@_K@Z", static_cast<uint64_t*>(q), uint64_t(8));
    const uint64_t table[] = {S::template callback<&move_item>(), S::template callback<&copy_item>(), S::template callback<&take_item>(), 0, S::template callback<&make_page>(), S::template callback<&free_page>()};
    q[0] = reinterpret_cast<uint64_t>(table);
    uint32_t random = 1;
    int64_t next = 0;
    g_items.moved = g_items.copied = g_items.taken = g_items.pages = 0;
    for (int round = 0; round < 600; ++round) {
        random = random * 1103515245 + 12345;
        const int what = (random >> 16) % 5;
        int64_t value = next;
        if (what < 2) { S::template call<void>("?_Internal_push" QUEUE("IEAAXPEBX@Z"), static_cast<uint64_t*>(q), &value); ++next; }
        else if (what == 2) { S::template call<void>("?_Internal_move_push" QUEUE("IEAAXPEAX@Z"), static_cast<uint64_t*>(q), &value); ++next; }
        else {
            value = -7;
            const bool any = S::template call<bool>("?_Internal_pop_if_present" QUEUE("IEAA_NPEAX@Z"), static_cast<uint64_t*>(q), &value);
            log("pop %d %lld", any, static_cast<long long>(value));
        }
        if (round % 100 == 0) log("empty %d, %d moved %d copied %d taken", S::template call<bool>("?_Internal_empty" QUEUE("IEBA_NXZ"), static_cast<uint64_t*>(q)), g_items.moved.load(), g_items.copied.load(), g_items.taken.load());
    }
    int64_t out = 0;
    int rest = 0;
    while (S::template call<bool>("?_Internal_pop_if_present" QUEUE("IEAA_NPEAX@Z"), static_cast<uint64_t*>(q), &out)) ++rest;
    log("rest %d last %lld", rest, static_cast<long long>(out));
    // Several threads: nothing is lost or repeated, and each thread's items come out in order.
    constexpr int kThreads = 4, kEach = 5000;
    std::atomic<int> left{kThreads * kEach}, wrong{0};
    std::atomic<int64_t> sum{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&, t] { for (int i = 1; i <= kEach; ++i) { const int64_t v = int64_t(t) << 32 | i; S::template call<void>("?_Internal_push" QUEUE("IEAAXPEBX@Z"), static_cast<uint64_t*>(q), &v); } });
        threads.emplace_back([&] {
            int32_t last[kThreads] = {};
            while (left > 0) {
                int64_t v = 0;
                if (!S::template call<bool>("?_Internal_pop_if_present" QUEUE("IEAA_NPEAX@Z"), static_cast<uint64_t*>(q), &v)) { std::this_thread::yield(); continue; }
                --left;
                sum += int32_t(v);
                if (int32_t(v) <= last[v >> 32]) ++wrong;
                last[v >> 32] = int32_t(v);
            }
        });
    }
    for (std::thread& t : threads) t.join();
    log("threads: left %d sum %lld out of order %d", left.load(), static_cast<long long>(sum.load()), wrong.load());
    S::template call<void>("?_Internal_finish_clear" QUEUE("IEAAXXZ"), static_cast<uint64_t*>(q));
    log("pages left %d", g_items.pages.load());
    S::template call<void>("??1_Concurrent_queue_base_v4@details@Concurrency@@MEAA@XZ", static_cast<uint64_t*>(q));
}

template <class S> void containers(Log& log) {
    uint64_t a = 9, b = 9;
    S::template call<void*>("??0_Container_base12@std@@QEAA@XZ", &a);
    S::template call<void*>("??0_Container_base12@std@@QEAA@XZ", &b);
    log("made %d %d", int(a), int(b));
    uint64_t proxies[2][2], iterators[2][2];
    proxies[0][0] = reinterpret_cast<uint64_t>(&a); proxies[0][1] = reinterpret_cast<uint64_t>(iterators[0]); proxies[1][0] = reinterpret_cast<uint64_t>(&b); proxies[1][1] = 0;
    iterators[0][0] = iterators[1][0] = reinterpret_cast<uint64_t>(proxies[0]); iterators[0][1] = reinterpret_cast<uint64_t>(iterators[1]); iterators[1][1] = 0;
    a = reinterpret_cast<uint64_t>(proxies[0]); b = reinterpret_cast<uint64_t>(proxies[1]);
    S::template call<void>("?_Swap_all@_Container_base12@std@@QEAAXAEAU12@@Z", &a, &b);
    log("swapped %d %d", a == reinterpret_cast<uint64_t>(proxies[1]) && b == reinterpret_cast<uint64_t>(proxies[0]), proxies[0][0] == reinterpret_cast<uint64_t>(&b) && proxies[1][0] == reinterpret_cast<uint64_t>(&a));
    S::template call<void>("?_Orphan_all@_Container_base12@std@@QEAAXXZ", &b);
    log("alone %d %d %d", iterators[0][0] == 0, iterators[1][0] == 0, proxies[0][1] == 0);
    S::template call<void>("?_Swap_all@_Container_base0@std@@QEAAXAEAU12@@Z", &a, &b);
    S::template call<void>("?_Orphan_all@_Container_base0@std@@QEAAXXZ", &a);
    log("kept %d", a == reinterpret_cast<uint64_t>(proxies[1]));
    a = 0;
    S::template call<void>("??1_Container_base12@std@@QEAA@XZ", &a);
    for (int kind = 0; kind < 4; ++kind) {
        int32_t l[2] = {9, 9}, inner[2] = {9, 9};
        S::template call<void*>("??0_Lockit@std@@QEAA@H@Z", static_cast<int32_t*>(l), kind);
        S::template call<void*>("??0_Lockit@std@@QEAA@H@Z", static_cast<int32_t*>(inner), kind);
        log("lock %d %d", l[0], inner[0]);
        S::template call<void>("??1_Lockit@std@@QEAA@XZ", static_cast<int32_t*>(inner));
        S::template call<void>("??1_Lockit@std@@QEAA@XZ", static_cast<int32_t*>(l));
    }
}

#define CTYPE_D "@?$ctype@D@std@@"
#define CTYPE_W "@?$ctype@_W@std@@"
#define CODEC "@?$codecvt@_WDH@std@@"
template <class S> void locale(Log& log) {
    void* l = S::template call<void*>("?_Init@locale@std@@CAPEAV_Locimp@12@_N@Z", true);
    log("same %d", l == S::template call<void*>("?_Getgloballocale@locale@std@@CAPEAV_Locimp@12@XZ"));
    log("categories%s transparent%s", words(static_cast<uint8_t*>(l) + 0x18, 0xC, 4).c_str(), words(static_cast<uint8_t*>(l) + 0x24, 1, 1).c_str());
    log("name %s", *reinterpret_cast<char**>(static_cast<uint8_t*>(l) + 0x28));
    void* at[2] = {l, nullptr};
    void *narrow = nullptr, *wide = nullptr, *codec = nullptr;
    log("category %llu", S::template call<unsigned long long>("?_Getcat" CTYPE_D "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", &narrow, static_cast<void**>(at)));
    log("category %llu", S::template call<unsigned long long>("?_Getcat" CTYPE_W "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", &wide, static_cast<void**>(at)));
    log("category %llu", S::template call<unsigned long long>("?_Getcat" CODEC "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", &codec, static_cast<void**>(at)));
    void* kept = narrow;
    S::template call<unsigned long long>("?_Getcat" CTYPE_D "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", &narrow, static_cast<void**>(at));
    log("kept %d, nobody %llu", kept == narrow, S::template call<unsigned long long>("?_Getcat" CTYPE_D "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", static_cast<void**>(nullptr), static_cast<void**>(at)));
    log("codec%s %s", words(static_cast<uint8_t*>(codec) + 8, 4, 4).c_str(), words(static_cast<uint8_t*>(codec) + 0x10, 0x2C, 4).c_str());
    log("narrow%s", words(static_cast<uint8_t*>(narrow) + 8, 4, 4).c_str());
    const int16_t* masks;
    std::memcpy(&masks, static_cast<uint8_t*>(narrow) + 0x18, 8);
    for (int i = 0; i < 256; ++i) log("mask %d %x", i, uint16_t(masks[i]));
    for (int i = 0; i < 256; ++i) {
        const char ch = char(i);
        const char lower = S::template call<char>("?tolower" CTYPE_D "QEBADD@Z", narrow, ch);
        const char upper = method<S, char>(narrow, 6, ch);
        const char wider = method<S, char>(narrow, 8, ch);
        const char narrower = method<S, char>(narrow, 10, ch, '?');
        log("char %x lower %x upper %x widen %x narrow %x", i, uint8_t(lower), uint8_t(upper), uint8_t(wider), uint8_t(narrower));
    }
    for (int i = 0; i < 0x460; ++i) {
        if (i == 0x180) i = 0x391; else if (i == 0x3CA) i = 0x400;
        const char16_t ch = char16_t(i);
        int types = 0;
        for (const int bit : {1, 2, 4, 8, 16, 32, 64, 128, 256}) if (S::template call<bool>("?is" CTYPE_W "QEBA_NF_W@Z", wide, int16_t(bit), ch)) types |= bit;
        const char16_t lower = S::template call<char16_t>("?tolower" CTYPE_W "QEBA_W_W@Z", wide, ch);
        const char16_t upper = method<S, char16_t>(wide, 10, ch);
        const char narrower = method<S, char>(wide, 14, ch, '?');
        log("wide %x types %x lower %x upper %x narrow %x widen %x", i, types, lower, upper, uint8_t(narrower), i < 256 ? S::template call<char16_t>("?widen" CTYPE_W "QEBA_WD@Z", wide, char(i)) : 0);
    }
    char text[] = "Hello, WORLD 42";
    const char* end = S::template call<const char*>("?tolower" CTYPE_D "QEBAPEBDPEADPEBD@Z", narrow, static_cast<char*>(text), static_cast<const char*>(text + 15));
    log("all %s %d", text, int(end - text));
    method<S, const char*>(narrow, 5, static_cast<char*>(text), static_cast<const char*>(text + 15));
    log("all %s", text);
    char16_t large[] = u"Hello, WORLD 42 \u00C9";
    S::template call<const char16_t*>("?tolower" CTYPE_W "QEBAPEB_WPEA_WPEB_W@Z", wide, static_cast<char16_t*>(large), static_cast<const char16_t*>(large + 17));
    log("all%s", words(large, 34, 2).c_str());
    int16_t types[17] = {};
    method<S, const char16_t*>(wide, 3, static_cast<const char16_t*>(large), static_cast<const char16_t*>(large + 15), static_cast<int16_t*>(types));
    log("types%s", words(types, 34, 2).c_str());
    log("scan %d %d", int(method<S, const char16_t*>(wide, 5, int16_t(8), static_cast<const char16_t*>(large), static_cast<const char16_t*>(large + 17)) - large), int(method<S, const char16_t*>(wide, 6, int16_t(0x103), static_cast<const char16_t*>(large), static_cast<const char16_t*>(large + 17)) - large));

    // codecvt<wchar_t, char, mbstate_t>
    for (const char16_t* from : {u"abc", u"a\u00E9b", u"a\u20ACb", u""}) for (const int room : {0, 2, 8}) {
        int32_t state = 0;
        const size_t n = std::char_traits<char16_t>::length(from);
        const char16_t* left = nullptr;
        char out[9] = "........", *out_left = nullptr;
        const int r = S::template call<int>("?out" CODEC "QEBAHAEAHPEB_W1AEAPEB_WPEAD3AEAPEAD@Z", codec, &state, from, from + n, &left, static_cast<char*>(out), static_cast<char*>(out + room), &out_left);
        log("out %d read %d wrote %d %x %x %x", r, int(left - from), int(out_left - out), uint8_t(out[0]), uint8_t(out[1]), uint8_t(out[2]));
    }
    for (const char* from : {"abc", "a\xE9" "b", ""}) for (const int room : {0, 2, 8}) {
        int32_t state = 0;
        const size_t n = std::strlen(from);
        const char* left = nullptr;
        char16_t out[9] = u"........", *out_left = nullptr;
        const int r = method<S, int>(codec, 6, &state, from, from + n, &left, static_cast<char16_t*>(out), static_cast<char16_t*>(out + room), &out_left);
        log("in %d read %d wrote %d %x %x %x", r, int(left - from), int(out_left - out), out[0], out[1], out[2]);
        log("length %d", method<S, int>(codec, 9, &state, from, from + n, uint64_t(room)));
    }
    log("codec %d %d %d", method<S, bool>(codec, 3), method<S, int>(codec, 4), method<S, int>(codec, 5));

    uint64_t facet[3];
    std::memset(facet, 0xCC, sizeof facet);
    S::template call<void*>("??0facet@locale@std@@IEAA@_K@Z", static_cast<uint64_t*>(facet), uint64_t(1));
    log("facet%s", words(facet, sizeof facet).c_str());
    log("table %d", facet[0] == reinterpret_cast<uint64_t>(data<S>("??_7facet@locale@std@@6B@")));
    S::template call<void>("?_Incref@facet@locale@std@@UEAAXXZ", static_cast<uint64_t*>(facet));
    log("references%s", words(facet + 1, 4, 4).c_str());
    log("last %d", S::template call<void*>("?_Decref@facet@locale@std@@UEAAPEAV_Facet_base@3@XZ", static_cast<uint64_t*>(facet)) != nullptr);
    log("last %d", S::template call<void*>("?_Decref@facet@locale@std@@UEAAPEAV_Facet_base@3@XZ", static_cast<uint64_t*>(facet)) == facet);
    uint64_t made[8];
    std::memset(made, 0xCC, sizeof made);
    S::template call<void*>("??0?$codecvt@_WDH@std@@QEAA@_K@Z", static_cast<uint64_t*>(made), uint64_t(1));
    log("codecvt%s table %d", words(made + 1, sizeof made - 8, 4).c_str(), made[0] == reinterpret_cast<uint64_t>(data<S>("??_7" "?$codecvt@_WDH@std@@6B@")));
    for (const char* id : {"?id" CODEC "2V0locale@2@A", "?id@?$collate@D@std@@2V0locale@2@A", "?id@?$collate@_W@std@@2V0locale@2@A", "?id" CTYPE_D "2V0locale@2@A", "?id" CTYPE_W "2V0locale@2@A"}) {
        void* p = data<S>(id);
        const uint64_t first = S::template call<uint64_t>("??Bid@locale@std@@QEAA_KXZ", p), second = S::template call<uint64_t>("??Bid@locale@std@@QEAA_KXZ", p);
        log("id %d %d", first != 0, first == second);
    }
    // A copy of the locale with a facet of the program's.
    auto* copy = S::template call<uint8_t*>("?_New_Locimp@_Locimp@locale@std@@CAPEAV123@AEBV123@@Z", l);
    log("copy %d%s", copy != l, words(copy + 8, 4, 4).c_str());
    facet[1] = 0;
    S::template call<void>("?_Locimp_Addfac@_Locimp@locale@std@@CAXPEAV123@PEAVfacet@23@_K@Z", static_cast<void*>(copy), static_cast<uint64_t*>(facet), uint64_t(45));
    uint64_t** facets;
    uint64_t count;
    std::memcpy(&facets, copy + 0x10, 8); std::memcpy(&count, copy + 0x18, 8);
    log("added %d of %llu, references%s", facets[45] == facet, static_cast<unsigned long long>(count), words(facet + 1, 4, 4).c_str());
    alignas(16) uint8_t info[0x70];
    std::memset(info, 0xCC, sizeof info);
    S::template call<void*>("??0_Locinfo@std@@QEAA@PEBD@Z", static_cast<uint8_t*>(info), "C");
    log("information %s", *reinterpret_cast<char**>(info + 0x58));
    S::template call<void*>("??4?$_Yarn@D@std@@QEAAAEAV01@PEBD@Z", static_cast<uint8_t*>(info + 0x48), "other");
    log("text %s", *reinterpret_cast<char**>(info + 0x48));
    S::template call<void>("??1_Locinfo@std@@QEAA@XZ", static_cast<uint8_t*>(info));
}

template <class S, class C> void buffer_of(Log& log) {
    using Int = std::conditional_t<sizeof(C) == 1, int32_t, uint16_t>;
    const auto call = [&]<class R>(R*, const char* start, const char* narrow, const char* wide, auto... a) { return S::template call<R>(name<C>(start, narrow, wide).c_str(), a...); };
    static constexpr Int* kInt = nullptr; static constexpr int64_t* kLong = nullptr;
#define INT(function, narrow, wide, ...) int(call(kInt, "?" function "@?$basic_streambuf", narrow, wide, static_cast<void*>(b.buffer) __VA_OPT__(,) __VA_ARGS__))
    {
        alignas(16) uint8_t raw[0x70];
        std::memset(raw, 0xCC, sizeof raw);
        S::template call<void*>(name<C>("??0?$basic_streambuf", "IEAA@XZ").c_str(), static_cast<void*>(raw));
        log("made%s", words(raw + 8, sizeof raw - 8).c_str());
        for (const unsigned slot : {3u, 4u}) log("slot %u %d", slot, int(method<S, Int>(raw, slot, Int(65))));
        log("more %lld", static_cast<long long>(method<S, int64_t>(raw, 5)));
        for (const unsigned slot : {6u, 7u}) log("slot %u %d", slot, int(method<S, Int>(raw, slot)));
        int64_t position[4] = {9, 9, 9, 9};
        method<S, void*>(raw, 10, static_cast<int64_t*>(position), int64_t(3), 0, 3);
        log("offset %lld %lld %d", static_cast<long long>(position[0]), static_cast<long long>(position[1]), int32_t(position[2]));
        int64_t where[3] = {5, 0, 0};
        method<S, void*>(raw, 11, static_cast<int64_t*>(position), static_cast<int64_t*>(where), 3);
        log("position %lld %lld %d", static_cast<long long>(position[0]), static_cast<long long>(position[1]), int32_t(position[2]));
        log("set %d sync %d", method<S, void*>(raw, 12, static_cast<C*>(nullptr), int64_t(0)) == raw, method<S, int32_t>(raw, 13));
        S::template call<void>(name<C>("??1?$basic_streambuf", "UEAA@XZ").c_str(), static_cast<void*>(raw));
    }
    {
        Memory<S, C> b(512, "0123\xFF" "56789");
        log("get %d", INT("sgetc", "QEAAHXZ", "QEAAGXZ"));
        log("bump %d", INT("sbumpc", "QEAAHXZ", "QEAAGXZ"));
        log("next %d", INT("snextc", "QEAAHXZ", "QEAAGXZ"));
        C out[8] = {};
        log("many %lld", static_cast<long long>(call(kLong, "?xsgetn@?$basic_streambuf", "MEAA_JPEAD_J@Z", "MEAA_JPEA_W_J@Z", static_cast<void*>(b.buffer), static_cast<C*>(out), int64_t(3))));
        log("read%s left %d", words(out, sizeof out, sizeof(C)).c_str(), b.left());
        for (int i = 0; i < 6; ++i) log("next %d", INT("snextc", "QEAAHXZ", "QEAAGXZ"));
        for (int i = 0; i < 2; ++i) { log("bump %d", INT("sbumpc", "QEAAHXZ", "QEAAGXZ")); log("uflow %d", INT("uflow", "MEAAHXZ", "MEAAGXZ")); }
        log("many %lld left %d", static_cast<long long>(call(kLong, "?xsgetn@?$basic_streambuf", "MEAA_JPEAD_J@Z", "MEAA_JPEA_W_J@Z", static_cast<void*>(b.buffer), static_cast<C*>(out), int64_t(3))), b.left());
        log("more %lld", static_cast<long long>(call(kLong, "?showmanyc@?$basic_streambuf", "MEAA_JXZ", "MEAA_JXZ", static_cast<void*>(b.buffer))));
    }
    {
        Memory<S, C> b(5);
        const C text[] = {'a', 'b', C(0xE9), 'd', 'e', 'f', 'g', 0};
        log("put %d", INT("sputc", "QEAAHD@Z", "QEAAG_W@Z", text[2]));
        log("many %lld", static_cast<long long>(call(kLong, "?sputn@?$basic_streambuf", "QEAA_JPEBD_J@Z", "QEAA_JPEB_W_J@Z", static_cast<void*>(b.buffer), static_cast<const C*>(text), int64_t(2))));
        C* at = call(static_cast<C**>(nullptr), "?_Pninc@?$basic_streambuf", "IEAAPEADXZ", "IEAAPEA_WXZ", static_cast<void*>(b.buffer));
        *at = 'x';
        log("at %d", int(call(static_cast<C**>(nullptr), "?pptr@?$basic_streambuf", "IEBAPEADXZ", "IEBAPEA_WXZ", static_cast<void*>(b.buffer)) - b.text));
        log("many %lld", static_cast<long long>(call(kLong, "?xsputn@?$basic_streambuf", "MEAA_JPEBD_J@Z", "MEAA_JPEB_W_J@Z", static_cast<void*>(b.buffer), static_cast<const C*>(text), int64_t(7))));
        log("put %d", INT("sputc", "QEAAHD@Z", "QEAAG_W@Z", text[0]));
        log("text %s", b.written().c_str());
        if constexpr (sizeof(C) == 1)
            log("ends %d %d %d", S::template call<char*>("?eback@?$basic_streambuf" OF_D "IEBAPEADXZ", static_cast<void*>(b.buffer)) == nullptr, S::template call<char*>("?egptr@?$basic_streambuf" OF_D "IEBAPEADXZ", static_cast<void*>(b.buffer)) == nullptr,
                int(S::template call<char*>("?epptr@?$basic_streambuf" OF_D "IEBAPEADXZ", static_cast<void*>(b.buffer)) - reinterpret_cast<char*>(b.text)));
    }
#undef INT
}
template <class S> void buffers(Log& log) { buffer_of<S, char>(log); buffer_of<S, char16_t>(log); }

template <class S, class C> void streams_of(Log& log) {
    const auto tidy = [](std::string s) { return s; };
    Memory<S, C> b;
    alignas(16) uint8_t raw[0xA0];
    for (int kind = 0; kind < 3; ++kind) for (const bool none : {false, true}) {
        std::memset(raw, 0xCC, sizeof raw);
        void* buffer = none ? nullptr : static_cast<void*>(b.buffer);
        const std::string start = kind == 0 ? "??0?$basic_istream" : kind == 1 ? "??0?$basic_ostream" : "??0?$basic_iostream";
        if (kind == 2) S::template call<void*>(name<C>(start.c_str(), "QEAA@" BUFFER_D "@Z", "QEAA@" BUFFER_W "@Z").c_str(), static_cast<void*>(raw), buffer, 1);
        else S::template call<void*>(name<C>(start.c_str(), "QEAA@" BUFFER_D "_N@Z", "QEAA@" BUFFER_W "_N@Z").c_str(), static_cast<void*>(raw), buffer, false, 1);
        const int at = kind == 0 ? 0x18 : kind == 1 ? 0x10 : 0x20;
        int32_t bases[2], farther;
        std::memcpy(&farther, raw + at - 4, 4);
        std::memcpy(bases, *reinterpret_cast<int32_t**>(raw), 8);
        log("kind %d none %d bases %d %d farther %d%s", kind, none, bases[0], bases[1], farther, tidy(words(raw + at, 0x58)).c_str());
        if (kind == 2) { std::memcpy(bases, *reinterpret_cast<int32_t**>(raw + 0x10), 8); log("output %d %d", bases[0], bases[1]); }
        if (kind != 1) log("count%s", words(raw + 8, 8).c_str());
        // Destroyed as the program would: by its virtual destructor, without freeing.
        void* object = raw + at;
        log("destroyed %d", method<S, void*>(object, 0, 0u) == raw);
    }
    // As part of a larger class: its basic_ios is somewhere else.
    for (int kind = 0; kind < 3; ++kind) {
        std::memset(raw, 0xCC, sizeof raw);
        static const int32_t farther_bases[2] = {0, 0x38}, output_bases[2] = {0, 0x28};
        const int32_t *p = farther_bases, *q = output_bases;
        std::memcpy(raw, &p, 8);
        if (kind == 2) std::memcpy(raw + 0x10, &q, 8);
        S::template call<void*>(name<C>("??0?$basic_ios", "IEAA@XZ").c_str(), static_cast<void*>(raw + 0x38));
        const std::string start = kind == 0 ? "??0?$basic_istream" : kind == 1 ? "??0?$basic_ostream" : "??0?$basic_iostream";
        if (kind == 2) S::template call<void*>(name<C>(start.c_str(), "QEAA@" BUFFER_D "@Z", "QEAA@" BUFFER_W "@Z").c_str(), static_cast<void*>(raw), static_cast<void*>(b.buffer), 0);
        else S::template call<void*>(name<C>(start.c_str(), "QEAA@" BUFFER_D "_N@Z", "QEAA@" BUFFER_W "_N@Z").c_str(), static_cast<void*>(raw), static_cast<void*>(b.buffer), false, 0);
        log("part %d%s", kind, words(raw + 0x34, 4, 4).c_str());
        log("ios%s", words(raw + 0x40, 0x40).c_str());
        const int own = kind == 0 ? 0x18 : kind == 1 ? 0x10 : 0x20;
        S::template call<void>(name<C>(kind == 0 ? "??1?$basic_istream" : kind == 1 ? "??1?$basic_ostream" : "??1?$basic_iostream", "UEAA@XZ").c_str(), static_cast<void*>(raw + own));
        log("after%s", words(raw + 0x34, 4, 4).c_str());
        S::template call<void>(name<C>("??1?$basic_ios", "UEAA@XZ").c_str(), static_cast<void*>(raw + 0x38));
        log("gone%s", words(raw + 0x40, 0x38).c_str());
    }
}
template <class S> void streams(Log& log) {
    streams_of<S, char>(log);
    streams_of<S, char16_t>(log);
    Memory<S, char> b;
    Stream<S, char, true> s(b.buffer);
    const auto clear = [&](int state, bool again) { return thrown([&] { S::template call<void>("?clear@?$basic_ios" OF_D "QEAAXH_N@Z", static_cast<void*>(s.ios), state, again); }); };
    const auto set = [&](int state, bool again) { return thrown([&] { S::template call<void>("?setstate@?$basic_ios" OF_D "QEAAXH_N@Z", static_cast<void*>(s.ios), state, again); }); };
    for (const int state : {0, 1, 2, 4, 7, 0x10, 0xFF}) { clear(state, false); log("clear %x", s.ios->state); }
    clear(0, false);
    for (const int state : {0, 1, 2, 4}) { set(state, false); log("set %x", s.ios->state); }
    for (const int mask : {1, 2, 4, 7}) {
        s.ios->state = 0;
        s.ios->exceptions = mask;
        for (const int state : {0, 1, 2, 4, 6, 7}) { log("mask %x %x %s", mask, state, clear(state, false).c_str()); log("state %x", s.ios->state); }
        log("again %s", set(0, false).c_str());
    }
    s.ios->exceptions = 0;
    clear(0, false);
    log("flags %x", S::template call<int>("?flags@ios_base@std@@QEBAHXZ", static_cast<void*>(s.ios)));
    log("width %d", int(S::template call<int64_t>("?width@ios_base@std@@QEAA_J_J@Z", static_cast<void*>(s.ios), int64_t(12))));
    log("width %d", int(S::template call<int64_t>("?width@ios_base@std@@QEBA_JXZ", static_cast<void*>(s.ios))));
    void* l[2] = {};
    log("locale %d", S::template call<void*>("?getloc@ios_base@std@@QEBA?AVlocale@2@XZ", static_cast<void*>(s.ios), static_cast<void**>(l)) == l);
    log("same %d", l[0] == S::template call<void*>("?_Getgloballocale@locale@std@@CAPEAV_Locimp@12@XZ"));
    // What is around each operation: the buffer's lock, the tied stream, unitbuf.
    Memory<S, char> other;
    Stream<S, char, true> tied(other.buffer);
    s.ios->width = 0;
    for (const bool tie : {false, true}) for (const int flags : {0x201, 0x203}) for (const int state : {0, 1, 2, 4}) for (const int result : {0, -1}) {
        s.ios->tie = tie ? static_cast<void*>(tied.raw) : nullptr;
        s.ios->flags = flags; s.ios->state = state; tied.ios->state = 0;
        g_sync_result = result;
        g_counts = {};
        S::template call<void*>("??6?$basic_ostream" OF_D "QEAAAEAV01@H@Z", static_cast<void*>(s.raw), 5);
        log("insert: lock %d unlock %d sync %d state %x tied %x", g_counts.lock, g_counts.unlock, g_counts.sync, s.ios->state, tied.ios->state);
        s.ios->state = state;
        g_counts = {};
        S::template call<void*>("?flush@?$basic_ostream" OF_D "QEAAAEAV12@XZ", static_cast<void*>(s.raw));
        log("flush: lock %d unlock %d sync %d state %x", g_counts.lock, g_counts.unlock, g_counts.sync, s.ios->state);
        s.ios->state = state;
        g_counts = {};
        S::template call<void>("?_Osfx@?$basic_ostream" OF_D "QEAAXXZ", static_cast<void*>(s.raw));
        log("end: lock %d sync %d state %x", g_counts.lock, g_counts.sync, s.ios->state);
    }
    g_sync_result = 0;
    for (const char* text : {"  12", "x", "   ", "\t\n5"}) for (const bool keep : {false, true}) for (const int state : {0, 1, 2}) for (const int flags : {0x200, 0x201}) {
        Memory<S, char> from(512, text);
        Stream<S, char, false> in(from.buffer);
        tied.ios->state = 0;
        in.ios->tie = tied.raw; in.ios->flags = flags; in.ios->state = state;
        g_counts = {};
        const bool ready = S::template call<bool>("?_Ipfx@?$basic_istream" OF_D "QEAA_N_N@Z", static_cast<void*>(in.raw), keep);
        log("begin %d left %d state %x lock %d sync %d", ready, from.left(), in.ios->state, g_counts.lock, g_counts.sync);
    }
    auto* out = data<S, uint8_t>("?cout@std@@3V?$basic_ostream@DU?$char_traits@D@std@@@1@A");
    log("cout%s", words(out + 0x18, 0x38).c_str());
}

namespace {
template <class S, class C, class T> void write(Log& log, const char* function, T value, int flags, int64_t precision, int64_t width, size_t room = 512) {
    Memory<S, C> b(room);
    Stream<S, C, true> s(b.buffer);
    s.ios->flags = flags; s.ios->precision = precision; s.ios->width = width; s.ios->fill = '*';
    S::template call<void*>((std::string("??6?$basic_ostream") + (sizeof(C) == 1 ? OF_D : OF_W) + "QEAAAEAV01@" + function + "@Z").c_str(), static_cast<void*>(s.raw), value);
    log("%s flags %x precision %d width %d: '%s' state %x width %d", function, flags, int(precision), int(width), b.written().c_str(), s.ios->state, int(s.ios->width));
}
}  // namespace
template <class S> void written(Log& log) {
    for (const int side : {0, 0x40, 0x80, 0x100}) for (const int base : {0, 0x200, 0x400, 0x800}) for (const int more : {0, 4, 8, 0x20, 0x2C}) for (const int width : {0, 14}) {
        const int f = side | base | more;
        write<S, char>(log, "F", int16_t(-300), f, 6, width); write<S, char>(log, "G", uint16_t(65000), f, 6, width); write<S, char>(log, "H", -70000, f, 6, width); write<S, char>(log, "I", 4000000000u, f, 6, width);
        write<S, char>(log, "J", 0, f, 6, width); write<S, char>(log, "K", 77u, f, 6, width); write<S, char>(log, "_J", int64_t(-5000000000), f, 6, width); write<S, char>(log, "_K", ~0ull, f, 6, width);
        write<S, char16_t>(log, "H", 1234, f, 6, width); write<S, char16_t>(log, "_K", uint64_t(1) << 40, f, 6, width);
        write<S, char>(log, "_N", true, f | (width ? 0x4000 : 0), 6, width); write<S, char>(log, "_N", false, f | (width ? 0x4000 : 0), 6, width);
    }
    for (const double v : {0.0, -0.0, 1.0, -2.5, 3.14159265358979, 1e10, 123456789.0, 1e-5, 1e300, 1.7976931348623157e308, 5e-324, double(INFINITY), double(-INFINITY)})
        for (const int style : {0, 0x1000, 0x2000, 0x3000}) for (const int more : {0, 4, 0x10, 0x20}) for (const int precision : {-1, 0, 3, 6, 17, 40}) {
            write<S, char>(log, "N", v, 0x200 | style | more, precision, 0);
            if (precision == 3) { write<S, char>(log, "N", v, 0x300 | style | more, precision, 20); write<S, char16_t>(log, "N", v, 0x240 | style | more, precision, 20); write<S, char>(log, "M", float(v), 0x200 | style | more, precision, 20); }
        }
    for (const size_t room : {0, 1, 3}) { write<S, char>(log, "H", 12345, 0x200, 6, 0, room); write<S, char>(log, "H", 1, 0x200, 6, 10, room); write<S, char>(log, "N", 1.25, 0x200, 6, 0, room); }
    Memory<S, char> b;
    Stream<S, char, true> s(b.buffer);
    static int32_t changed;
    struct Local { static void* change(void* base) { std::memcpy(&changed, static_cast<uint8_t*>(base) + 0x18, 4); return base; } };
    s.ios->flags = 0x777;
    log("manipulator %d", S::template call<void*>("??6?$basic_ostream" OF_D "QEAAAEAV01@P6AAEAVios_base@1@AEAV21@@Z@Z", static_cast<void*>(s.raw), S::template callback<&Local::change>()) == s.raw);
    log("called %x", changed);
}

namespace {
template <class S, class C, class T> void read(Log& log, const char* function, const char* text, int flags) {
    Memory<S, C> b(512, text);
    Stream<S, C, false> s(b.buffer);
    s.ios->flags = flags;
    T value = T(77);
    S::template call<void*>((std::string("??5?$basic_istream") + (sizeof(C) == 1 ? OF_D : OF_W) + "QEAAAEAV01@AEA" + function + "@Z").c_str(), static_cast<void*>(s.raw), &value);
    if constexpr (std::is_floating_point_v<T>) log("%s '%s' %x: %.17g state %x left %d", function, text, flags, double(value), s.ios->state, b.left());
    else log("%s '%s' %x: %lld state %x left %d", function, text, flags, static_cast<long long>(value), s.ios->state, b.left());
}
}  // namespace
template <class S> void taken(Log& log) {
    for (const char* t : {"12", " 12 ", "-12x", "+7", "--1", "-", "", " ", "0", "00012", "0x1F", "0X", "0xg", "017", "08", "32767", "32768", "-32768", "-32769", "65535", "65536", "-65535", "-65536", "2147483647", "2147483648", "-2147483648", "-2147483649",
             "4294967295", "4294967296", "-1", "-4294967295", "-4294967296", "9223372036854775807", "9223372036854775808", "-9223372036854775808", "-9223372036854775809", "18446744073709551615", "18446744073709551616", "-18446744073709551615",
             "99999999999999999999999999999999999999999999", "0000000000000000000000000000000000000000000000001", "1,234", "ff", "FFz", "1.5", "a", "12\n3"})
        for (const int flags : {0x201, 0x401, 0x801, 1, 0x200, 0xA01}) {
            read<S, char, int16_t>(log, "F", t, flags); read<S, char, uint16_t>(log, "G", t, flags); read<S, char, int32_t>(log, "H", t, flags); read<S, char, uint32_t>(log, "I", t, flags);
            read<S, char, int32_t>(log, "J", t, flags); read<S, char, uint32_t>(log, "K", t, flags); read<S, char, int64_t>(log, "_J", t, flags); read<S, char, uint64_t>(log, "_K", t, flags);
            read<S, char16_t, int32_t>(log, "H", t, flags);
        }
    // A float too small for its full precision is not here: Windows rounds it badly ("1e-40" is off by two units).
    for (const char* t : {"1", "1.5", "-2.25e3", "+.5", "5.", ".", "-.", "1e", "1e+", "1e5x", "1.5.6", "abc", "", "1e400", "-1e400", "1e-400", "1e39", "-1e-45", "3.4028235e38", "1e-46", "0.1", "0x10", "inf", "nan", "1,5", "123456789012345678901234567890", "0.000000000000000000000000000000000000001", "1d5", "7 8"})
        for (const int flags : {0x201, 0x200}) { read<S, char, double>(log, "N", t, flags); read<S, char, float>(log, "M", t, flags); read<S, char16_t, double>(log, "N", t, flags); }
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!open_library("msvcp110.dll")) { std::printf("skipped: msvcp110.dll is not on this computer\n"); return 77; }
    catch_throws();
    COMPARE_DLL(small); COMPARE_DLL(queue); COMPARE_DLL(containers); COMPARE_DLL(locale); COMPARE_DLL(buffers); COMPARE_DLL(streams); COMPARE_DLL(written); COMPARE_DLL(taken);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
