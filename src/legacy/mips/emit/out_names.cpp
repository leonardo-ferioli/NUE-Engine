// Names for guest functions. They are C functions of the program that is built, so they share one space with the C library of the host: a guest's `memcpy` must not take the place of the host's, and a function
// called `main` or `class` cannot exist. Such names get `_guest` after them.
#include "emit/out_layout.hpp"

#include <cstdio>
#include <iterator>
#include <set>
#include <string_view>

namespace nue::legacy::mips::recomp {

namespace {
// Names that begin with an underscore are not listed: all of them are the compiler's and the library's.
constexpr std::string_view kTaken[] = {
    // the language
    "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case", "catch", "char", "char8_t", "char16_t", "char32_t", "class", "compl", "concept", "const", "consteval",
    "constexpr", "constinit", "const_cast", "continue", "co_await", "co_return", "co_yield", "decltype", "default", "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false",
    "float", "for", "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq", "private", "protected", "public", "register",
    "reinterpret_cast", "requires", "return", "short", "signed", "sizeof", "static", "static_assert", "static_cast", "struct", "switch", "template", "this", "thread_local", "throw", "true", "try", "typedef",
    "typeid", "typename", "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq",
    // the generated code
    "base", "ctx", "import_slots", "main", "module", "nue", "placed", "resume", "std",
    // <ctype.h> <math.h> <setjmp.h> <signal.h> <stdio.h> <stdlib.h> <string.h> <time.h> <wchar.h>
    "isalnum", "isalpha", "isblank", "iscntrl", "isdigit", "isgraph", "islower", "isprint", "ispunct", "isspace", "isupper", "isxdigit", "tolower", "toupper", "isascii", "toascii",
    "acos", "acosf", "acosh", "acoshf", "asin", "asinf", "asinh", "asinhf", "atan", "atan2", "atan2f", "atanf", "atanh", "atanhf", "cbrt", "cbrtf", "ceil", "ceilf", "copysign", "copysignf", "cos", "cosf", "cosh",
    "coshf", "erf", "erff", "erfc", "erfcf", "exp", "exp2", "exp2f", "expf", "expm1", "expm1f", "fabs", "fabsf", "fdim", "fdimf", "finite", "finitef", "floor", "floorf", "fma", "fmaf", "fmax", "fmaxf", "fmin",
    "fminf", "fmod", "fmodf", "frexp", "frexpf", "gamma", "hypot", "hypotf", "ilogb", "ilogbf", "isinf", "isinff", "isnan", "isnanf", "j0", "j1", "jn", "ldexp", "ldexpf", "lgamma", "lgammaf", "llrint", "llrintf",
    "llround", "llroundf", "log", "log10", "log10f", "log1p", "log1pf", "log2", "log2f", "logb", "logbf", "logf", "lrint", "lrintf", "lround", "lroundf", "modf", "modff", "nan", "nanf", "nearbyint", "nearbyintf",
    "nextafter", "nextafterf", "pow", "powf", "remainder", "remainderf", "rint", "rintf", "round", "roundf", "scalbn", "scalbnf", "sin", "sincos", "sincosf", "sinf", "sinh", "sinhf", "sqrt", "sqrtf", "tan", "tanf",
    "tanh", "tanhf", "tgamma", "tgammaf", "trunc", "truncf", "y0", "y1", "yn",
    "longjmp", "setjmp", "siglongjmp", "sigsetjmp", "raise", "signal", "kill",
    "asprintf", "clearerr", "fclose", "fdopen", "feof", "ferror", "fflush", "fgetc", "fgetpos", "fgets", "fileno", "fopen", "fprintf", "fputc", "fputs", "fread", "freopen", "fscanf", "fseek", "fseeko", "fsetpos",
    "ftell", "ftello", "fwrite", "getc", "getchar", "getline", "gets", "getw", "pclose", "perror", "popen", "printf", "putc", "putchar", "puts", "putw", "remove", "rename", "rewind", "scanf", "setbuf", "setbuffer",
    "setvbuf", "snprintf", "sprintf", "sscanf", "stderr", "stdin", "stdout", "tmpfile", "tmpnam", "ungetc", "vasprintf", "vfprintf", "vprintf", "vscanf", "vsnprintf", "vsprintf", "vsscanf",
    "abort", "abs", "aligned_alloc", "alloca", "atexit", "atof", "atoi", "atol", "atoll", "bsearch", "calloc", "div", "ecvt", "exit", "fcvt", "free", "gcvt", "getenv", "itoa", "labs", "ldiv", "llabs", "lldiv",
    "malloc", "mblen", "mbstowcs", "mbtowc", "memalign", "mkstemp", "mktemp", "posix_memalign", "putenv", "qsort", "quick_exit", "rand", "rand_r", "random", "realloc", "setenv", "srand", "srandom", "strtod", "strtof",
    "strtol", "strtold", "strtoll", "strtoul", "strtoull", "system", "unsetenv", "utoa", "valloc", "wcstombs", "wctomb", "drand48", "lrand48", "srand48",
    "bcmp", "bcopy", "bzero", "ffs", "index", "memccpy", "memchr", "memcmp", "memcpy", "memmem", "memmove", "mempcpy", "memset", "rindex", "stpcpy", "stpncpy", "strcasecmp", "strcat", "strchr", "strcmp", "strcoll",
    "strcpy", "strcspn", "strdup", "strerror", "strerror_r", "stricmp", "strlcat", "strlcpy", "strlen", "strlwr", "strncasecmp", "strncat", "strncmp", "strncpy", "strndup", "strnicmp", "strnlen", "strpbrk", "strrchr",
    "strrev", "strsep", "strsignal", "strspn", "strstr", "strtok", "strtok_r", "strupr", "strxfrm", "swab",
    "asctime", "asctime_r", "clock", "clock_getres", "clock_gettime", "clock_settime", "ctime", "ctime_r", "difftime", "gmtime", "gmtime_r", "localtime", "localtime_r", "mktime", "strftime", "strptime", "time",
    "timezone", "tzname", "tzset", "gettimeofday", "settimeofday", "nanosleep",
    "wcscat", "wcschr", "wcscmp", "wcscpy", "wcslen", "wcsncpy", "wcsstr", "wmemcpy", "wmemset", "wprintf",
    // what a C library calls in the system below it, and what the libraries of consoles call the same
    "accept", "access", "alarm", "bind", "brk", "chdir", "chmod", "chown", "close", "closedir", "connect", "creat", "dup", "dup2", "environ", "errno", "execv", "execve", "execvp", "exec", "fchmod", "fcntl", "flock",
    "fork", "fstat", "fsync", "ftruncate", "getcwd", "gethostbyaddr", "gethostbyname", "gethostname", "getopt", "getpagesize", "getpeername", "getpid", "getsockname", "getsockopt", "getuid", "htonl", "htons",
    "inet_addr", "inet_aton", "inet_ntoa", "inet_ntop", "inet_pton", "ioctl", "isatty", "link", "listen", "lseek", "lstat", "madvise", "mkdir", "mkfifo", "mlock", "mmap", "mount", "mprotect", "msync", "munmap",
    "ntohl", "ntohs", "open", "opendir", "optarg", "opterr", "optind", "pause", "pipe", "poll", "pread", "pwrite", "read", "readdir", "readlink", "readv", "recv", "recvfrom", "recvmsg", "rmdir", "sbrk", "seekdir",
    "select", "send", "sendmsg", "sendto", "setsockopt", "shutdown", "sigaction", "sigprocmask", "sleep", "socket", "socketpair", "stat", "statfs", "symlink", "sync", "sysconf", "syscall", "tell", "telldir",
    "times", "truncate", "umask", "umount", "uname", "unlink", "usleep", "utime", "utimes", "wait", "waitpid", "write", "writev", "sched_yield",
};

bool taken(const std::string& name) {
    static const std::set<std::string_view> names(std::begin(kTaken), std::end(kTaken));
    return name[0] == '_' || names.count(name) != 0;
}

std::string letters(const std::string& name) {
    std::string out;
    for (const char c : name) out += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_';
    return out;
}
}  // namespace

std::string identifier(const std::string& prefix, const std::string& name) {
    std::string out = letters(name);
    if (out.empty()) return out;
    if (out[0] >= '0' && out[0] <= '9') out = "f_" + out;
    const bool ours = out == "module" || out == "placed" || out == "import_slots";                     // with the prefix, they are what the module file defines
    out = prefix + out;
    return ours || taken(out) ? out + "_guest" : out;
}

std::vector<std::string> function_names(const Program& program, const Config& config, const Analysis& analysis) {
    const std::vector<GuestFunction>& functions = analysis.functions;
    std::vector<std::string> names;
    std::map<std::string, unsigned> uses;
    const auto count = [&] { uses.clear(); for (const std::string& n : names) ++uses[n]; };
    for (const GuestFunction& f : functions) {
        char plain[16];
        std::snprintf(plain, sizeof plain, "sub_%08X", f.address);
        const std::string given = identifier(config.prefix, f.name);
        names.push_back(given.empty() ? config.prefix + plain : given);
    }
    count();
    for (size_t k = 0; k < functions.size(); ++k) if (uses[names[k]] > 1) {
        const std::string section = letters(program.sections[functions[k].section].name);
        const size_t first = section.find_first_not_of('_');
        if (first != std::string::npos) names[k] += "_" + section.substr(first);
    }
    count();
    for (size_t k = 0; k < functions.size(); ++k) if (uses[names[k]] > 1) {
        char where[24];
        std::snprintf(where, sizeof where, "_%u_%08X", functions[k].section, functions[k].address);
        names[k] += where;
    }
    return names;
}

}  // namespace nue::legacy::mips::recomp
