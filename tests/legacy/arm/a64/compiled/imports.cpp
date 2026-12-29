#include "a64/compiled/imports.hpp"
#include "a64/compiled/process.hpp"
#include "a64/compiled/subjects/subject.hpp"

#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace a64_compiled {
using namespace nue::legacy::arm;
namespace {

std::mutex g_mutex;
std::string g_text;

// `next` gives the arguments one after the other: those of a guest, or of this program.
template <class Next> void write(const char* format, Next&& next) {
    std::string out;
    char piece[40];
    for (const char* f = format; *f; ++f) {
        if (*f != '%') { out += *f; continue; }
        const bool wide = *++f == 'l';
        if (wide) ++f;
        piece[0] = 0;
        switch (*f) {
            case 'd': std::snprintf(piece, sizeof piece, "%" PRId64, wide ? next.template operator()<int64_t>() : int64_t(next.template operator()<int32_t>())); break;
            case 'u': std::snprintf(piece, sizeof piece, "%" PRIu64, wide ? next.template operator()<uint64_t>() : uint64_t(next.template operator()<uint32_t>())); break;
            case 'x': std::snprintf(piece, sizeof piece, "%" PRIx64, wide ? next.template operator()<uint64_t>() : uint64_t(next.template operator()<uint32_t>())); break;
            case 'f': {
                const double v = next.template operator()<double>();
                uint64_t bits;
                std::memcpy(&bits, &v, 8);
                if (v != v) std::snprintf(piece, sizeof piece, "nan");
                else std::snprintf(piece, sizeof piece, "%016" PRIx64, bits);
                break;
            }
            case 's': out += next.template operator()<const char*>(); break;
            case 'c': out += char(next.template operator()<int32_t>()); break;
            default: out += *f; break;
        }
        out += piece;
    }
    const std::lock_guard<std::mutex> lock(g_mutex);
    g_text += out;
}

// ---- the guest's side
void guest_say(const char* format, A64VarArgs more) { write(format, [&]<class T>() { return more.next<T>(); }); }
void* copy(void* to, const void* from, size_t n) { return std::memcpy(to, from, n); }
void* move(void* to, const void* from, size_t n) { return std::memmove(to, from, n); }
void* fill(void* to, int32_t v, size_t n) { return std::memset(to, v, n); }
int32_t compare(const void* a, const void* b, size_t n) { const int v = std::memcmp(a, b, n); return (v > 0) - (v < 0); }
size_t length(const char* s) { return std::strlen(s); }
int32_t compare_texts(const char* a, const char* b) { const int v = std::strcmp(a, b); return (v > 0) - (v < 0); }

// What LLVM's unwinder and the functions behind `throw` ask of a system (system/). Their messages go to where the subjects speak, and make the texts different.
void* allocate(size_t size) { return std::malloc(size); }
void release(void* p) { std::free(p); }
int32_t print(uint64_t, const char* format, A64VarArgs more) { write(format, [&]<class T>() { return more.next<T>(); }); return 0; }
int32_t flush(uint64_t) { return 0; }
[[noreturn]] void give_up(A64Context& c) { throw Process::Stopped("abort, called from\n" + a64_backtrace(c, 12)); }

// Division of 128 bits, which the compiler has from its own library, and shifts, which it leaves to that library when the code has to be small: two registers for each number.
using Unsigned = unsigned __int128;
__int128 divide_unsigned(__int128 a, __int128 b) { return __int128(Unsigned(a) / Unsigned(b)); }
__int128 rest_unsigned(__int128 a, __int128 b) { return __int128(Unsigned(a) % Unsigned(b)); }
__int128 divide(__int128 a, __int128 b) { return a / b; }
__int128 rest(__int128 a, __int128 b) { return a % b; }
__int128 shift_left(__int128 a, int32_t n) { return __int128(Unsigned(a) << n); }
__int128 shift_right(__int128 a, int32_t n) { return __int128(Unsigned(a) >> n); }
__int128 shift_right_signed(__int128 a, int32_t n) { return a >> n; }

// What a C++ compiler calls: destructors of static objects, objects inside functions, and a virtual function that nobody wrote.
int32_t at_exit(uint64_t, uint64_t, uint64_t) { return 0; }                         // the program never ends
int32_t begin_static(uint8_t* done) { return !*done; }
void end_static(uint8_t* done) { *done = 1; }
[[noreturn]] void pure_virtual() { throw Process::Stopped("a pure virtual function was called"); }

}  // namespace

std::string said() {
    const std::lock_guard<std::mutex> lock(g_mutex);
    return std::exchange(g_text, {});
}

std::map<std::string, A64Function> imports() {
    return {
        {"say", a64_host<&guest_say>},
        {"run_threads", a64_host<&Process::run_threads>},
        {"memcpy", a64_host<&copy>},
        {"memmove", a64_host<&move>},
        {"memset", a64_host<&fill>},
        {"memcmp", a64_host<&compare>},
        {"strlen", a64_host<&length>},
        {"strcmp", a64_host<&compare_texts>},
        {"malloc", a64_host<&allocate>},
        {"free", a64_host<&release>},
        {"fprintf", a64_host<&print>},
        {"fflush", a64_host<&flush>},
        {"abort", a64_host<&give_up>},
        {"dl_iterate_phdr", a64_host<&Process::tell_modules>},
        {"__udivti3", a64_host<&divide_unsigned>},
        {"__umodti3", a64_host<&rest_unsigned>},
        {"__divti3", a64_host<&divide>},
        {"__modti3", a64_host<&rest>},
        {"__ashlti3", a64_host<&shift_left>},
        {"__lshrti3", a64_host<&shift_right>},
        {"__ashrti3", a64_host<&shift_right_signed>},
        {"__cxa_atexit", a64_host<&at_exit>},
        {"__cxa_guard_acquire", a64_host<&begin_static>},
        {"__cxa_guard_release", a64_host<&end_static>},
        {"__cxa_pure_virtual", a64_host<&pure_virtual>},
    };
}

}  // namespace a64_compiled

// ---- the same for the subjects that were compiled for this machine
extern "C" void say(const char* format, ...) {
    va_list more;
    va_start(more, format);
    a64_compiled::write(format, [&more]<class T>() -> T { return va_arg(more, T); });
    va_end(more);
}
extern "C" void run_threads(void (*f)(void* user, uint32_t number), void* user, uint32_t count) {
    std::vector<std::thread> threads;
    for (uint32_t k = 0; k < count; ++k) threads.emplace_back(f, user, k);
    for (std::thread& t : threads) t.join();
}
