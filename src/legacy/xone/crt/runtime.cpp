// Start and end of the program, memory, errors, random numbers, time.
#include "crt/crt.hpp"
#include "cxx/std_exceptions.hpp"
#include "kernel/api.hpp"

#include <ctime>
#include <iterator>
#include <mutex>
#include <vector>

namespace nue::legacy::xone::crt {

int& error() { thread_local int value = 0; return value; }
void* allocate(uint64_t bytes) { return kernel::HeapAlloc(kernel::GetProcessHeap(), 0, bytes ? bytes : 1); }
void release(void* p) { if (p) kernel::HeapFree(kernel::GetProcessHeap(), 0, p); }

namespace {
std::atomic<uint64_t> g_invalid{0}, g_purecall{0};
struct ExitTable { std::mutex mutex; std::vector<uint64_t> functions; };
ExitTable& exits() { static auto* t = new ExitTable; return *t; }

int* errno_() { return &error(); }
uint64_t set_invalid_parameter_handler(uint64_t handler) { return g_invalid.exchange(handler); }
uint64_t set_purecall_handler(uint64_t handler) { return g_purecall.exchange(handler); }
int purecall(X64Context& c) {
    if (const uint64_t handler = g_purecall) call_guest<void>(c, handler);
    fatal("xone: the title called a pure virtual function");
}
void terminate_(X64Context&) { fatal("xone: the title called terminate()"); }
void amsg_exit(int number) { fatal("xone: the title's runtime could not start (R6%03d)", number); }

// ---- memory
void* new_(X64Context& c, uint64_t bytes) {
    void* p = allocate(bytes);
    if (!p) cxx::raise(c, cxx::Std::bad_alloc, "bad allocation");
    return p;
}
void* malloc_(uint64_t bytes) { void* p = allocate(bytes); if (!p) error() = ENOMEM_; return p; }
void* calloc_(uint64_t count, uint64_t size) {
    if (size && count > ~0ull / size) { error() = ENOMEM_; return nullptr; }
    void* p = malloc_(count * size);
    if (p) std::memset(p, 0, size_t(count * size));
    return p;
}
void* realloc_(void* p, uint64_t bytes) {
    if (!p) return malloc_(bytes);
    if (!bytes) { release(p); return nullptr; }
    void* q = kernel::HeapReAlloc(kernel::GetProcessHeap(), 0, p, bytes);
    if (!q) error() = ENOMEM_;
    return q;
}
uint64_t msize(void* p) { return kernel::HeapSize(kernel::GetProcessHeap(), 0, p); }

// ---- start and end
void initterm(X64Context& c, const uint64_t* first, const uint64_t* last) { for (; first < last; ++first) if (*first) call_guest<void>(c, *first); }
int initterm_e(X64Context& c, const uint64_t* first, const uint64_t* last) {
    for (; first < last; ++first) if (*first) if (const int r = call_guest<int>(c, *first)) return r;
    return 0;
}
uint64_t onexit(uint64_t function) { ExitTable& t = exits(); std::lock_guard lock(t.mutex); t.functions.push_back(function); return function; }
uint64_t dllonexit(uint64_t function, uint64_t** begin, uint64_t** end) {       // the caller keeps the table, made with this library's malloc
    const uint64_t count = uint64_t(*end - *begin);
    auto* table = static_cast<uint64_t*>(realloc_(*begin, (count + 1) * 8));
    if (!table) return 0;
    table[count] = function;
    *begin = table;
    *end = table + count + 1;
    return function;
}
void cexit(X64Context& c) { run_exit_functions(c); }
void exit_(X64Context& c, int code) { run_exit_functions(c); exit_title(code); }
void quick_exit_(int code) { exit_title(code); }

struct Arguments {
    std::string line; std::vector<std::string> words; std::vector<char*> argv, env;
    char* pointer;
    Arguments() {
        line = configuration().command_line.empty() ? configuration().package_name + ".exe" : configuration().command_line;
        std::string word;
        bool quoted = false, any = false;
        for (const char ch : line) {
            if (ch == '"') { quoted = !quoted; any = true; }
            else if (!quoted && (ch == ' ' || ch == '\t')) { if (any) words.push_back(word); word.clear(); any = false; }
            else { word += ch; any = true; }
        }
        if (any) words.push_back(word);
        for (auto& w : words) argv.push_back(w.data());
        argv.push_back(nullptr);
        env.push_back(nullptr);
        pointer = line.data();
    }
};
Arguments& arguments() { static auto* a = new Arguments; return *a; }
const std::vector<std::string>& argument_words_() { return arguments().words; }
int getmainargs(int* argc, char*** argv, char*** env, int, const void*) {
    Arguments& a = arguments();
    *argc = int(a.words.size()); *argv = a.argv.data(); *env = a.env.data();
    return 0;
}
int g_fmode = 0, g_commode = 0;
void set_app_type(int) {}
void set_user_math_error(uint64_t) {}
int configthreadlocale(int) { return 2; }                       // _DISABLE_PER_THREAD_LOCALE: there is only "C"
void clean_names(void*) {}
int xcpt_filter(uint32_t, const void*) { return 0; }            // EXCEPTION_CONTINUE_SEARCH: whoever looks for handlers says that nobody has one

kernel::CriticalSection* locks() {
    static kernel::CriticalSection table[64];
    static const bool ready = [] { for (auto& l : table) kernel::InitializeCriticalSection(&l); return true; }();
    (void)ready;
    return table;
}
void lock(int number) { kernel::EnterCriticalSection(&locks()[number & 63]); }
void unlock(int number) { kernel::LeaveCriticalSection(&locks()[number & 63]); }

// ---- random numbers and time
uint32_t& seed() { thread_local uint32_t value = 1; return value; }
int rand_() { uint32_t& s = seed(); s = s * 214013u + 2531011u; return int(s >> 16 & 0x7FFF); }
void srand_(uint32_t value) { seed() = value; }
int64_t time64(int64_t* out) { const int64_t t = int64_t(std::time(nullptr)); if (out) *out = t; return t; }
struct Tm { int sec, min, hour, mday, mon, year, wday, yday, isdst; };
int to_tm(X64Context& c, Tm* out, const int64_t* in, bool local) {
    if (!out) return invalid_parameter(c, "_localtime64_s"), EINVAL_;
    std::memset(out, 0xFF, sizeof *out);
    if (!in) return invalid_parameter(c, "_localtime64_s"), EINVAL_;
    if (*in < 0 || *in > 0x793582AFF) return error() = EINVAL_;                                         // up to the year 3000
    const std::time_t t = std::time_t(*in);
    std::tm r{};
#if defined(_WIN32)
    if (local ? ::localtime_s(&r, &t) : ::gmtime_s(&r, &t)) return error() = EINVAL_;
#else
    if (!(local ? ::localtime_r(&t, &r) : ::gmtime_r(&t, &r))) return error() = EINVAL_;
#endif
    *out = {r.tm_sec, r.tm_min, r.tm_hour, r.tm_mday, r.tm_mon, r.tm_year, r.tm_wday, r.tm_yday, r.tm_isdst};
    return 0;
}
int localtime64_s(X64Context& c, Tm* out, const int64_t* in) { return to_tm(c, out, in, true); }
int gmtime64_s(X64Context& c, Tm* out, const int64_t* in) { return to_tm(c, out, in, false); }

#define E1(name, function) NUE_CRT_AS(name, function, Done, "")
const Export kExports[] = {
    E1("_errno", errno_), E1("_set_invalid_parameter_handler", set_invalid_parameter_handler), E1("_set_purecall_handler", set_purecall_handler), E1("_purecall", purecall), E1("?terminate@@YAXXZ", terminate_),
    E1("_amsg_exit", amsg_exit), E1("malloc", malloc_), E1("_malloc_crt", malloc_), E1("??3@YAXPEAX@Z", release), NUE_CRT_AS("??2@YAPEAX_K@Z", new_, Done, ""), E1("calloc", calloc_), E1("_calloc_crt", calloc_), E1("realloc", realloc_), E1("free", release), E1("_msize", msize),
    E1("?Alloc@Concurrency@@YAPEAX_K@Z", malloc_), E1("?Free@Concurrency@@YAXPEAX@Z", release),
    E1("_initterm", initterm), E1("_initterm_e", initterm_e), E1("_onexit", onexit), E1("__dllonexit", dllonexit), E1("_cexit", cexit), E1("exit", exit_), E1("_exit", quick_exit_), E1("__getmainargs", getmainargs),
    {"_acmdln", 0, [] { return reinterpret_cast<uint64_t>(&arguments().pointer); }, Status::Done, "SystemConfig::command_line"},
    {"_fmode", 0, [] { return reinterpret_cast<uint64_t>(&g_fmode); }, Status::Accepted, "files opened without \"t\" or \"b\" are text"},
    {"_commode", 0, [] { return reinterpret_cast<uint64_t>(&g_commode); }, Status::Accepted, ""},
    NUE_CRT_AS("__set_app_type", set_app_type, Accepted, ""), NUE_CRT_AS("__setusermatherr", set_user_math_error, Accepted, "mathematics never call it"),
    NUE_CRT_AS("_configthreadlocale", configthreadlocale, Accepted, "the locale is always \"C\""), NUE_CRT_AS("_XcptFilter", xcpt_filter, Accepted, "\"continue the search\""), NUE_CRT_AS("__CppXcptFilter", xcpt_filter, Accepted, "\"continue the search\""),
    NUE_CRT_AS("__clean_type_info_names_internal", clean_names, Accepted, "the names belong to the layer"),
    E1("_lock", lock), E1("_unlock", unlock), E1("rand", rand_), E1("srand", srand_), E1("_time64", time64), E1("_localtime64_s", localtime64_s), E1("_gmtime64_s", gmtime64_s),
};
}  // namespace
const std::vector<std::string>& argument_words() { return argument_words_(); }

int invalid_parameter(X64Context& c, const char* function, int code) {
    const uint64_t handler = g_invalid;
    if (!handler) fatal("xone: the title called %s with an invalid parameter (error %d) and has no handler for it", function, code);
    const uint64_t none = 0;
    call_guest<void>(c, handler, none, none, none, uint32_t(0), none);           // expression, function, file, line, reserved: as the release library calls it
    return error() = code;
}
void run_exit_functions(X64Context& c) {                        // the last first; one may add others
    ExitTable& t = exits();
    for (;;) {
        uint64_t f;
        { std::lock_guard lock(t.mutex); if (t.functions.empty()) return; f = t.functions.back(); t.functions.pop_back(); }
        call_guest<void>(c, f);
    }
}
void add_runtime() { add_library(kLibrary, kExports, std::size(kExports)); }
void add_exports() { add_format(); add_scan(); add_string(); add_convert(); add_math(); add_stdio(); add_runtime(); add_rtti(); add_concurrency(); add_tasks(); add_cancellation(); }

}  // namespace nue::legacy::xone::crt
