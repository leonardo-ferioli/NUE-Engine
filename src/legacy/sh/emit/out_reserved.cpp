// Names that a function of a guest cannot have in the host's program: words of C++, functions and macros of the C library and of the systems' (a definition of `open` in a program replaces the library's for everybody in it),
// and the words that generated code uses for itself.
#include "emit/out_names.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace nue::legacy::sh::recomp {

static constexpr std::string_view kWords[] = {
    // C++
    "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case", "catch", "char", "char16_t", "char32_t", "char8_t", "class", "co_await", "co_return", "co_yield", "compl", "concept",
    "const", "const_cast", "consteval", "constexpr", "constinit", "continue", "decltype", "default", "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float", "for",
    "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or", "or_eq", "private", "protected", "public", "register", "reinterpret_cast",
    "requires", "return", "short", "signed", "sizeof", "static", "static_assert", "static_cast", "struct", "switch", "template", "this", "thread_local", "throw", "true", "try", "typedef", "typeid", "typename", "union",
    "unsigned", "using", "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq",
    // generated code and its headers
    "base", "ctx", "nue", "ops", "resume", "std", "t", "target", "to_", "function_",
    // macros
    "EOF", "NULL", "assert", "errno", "linux", "offsetof", "stderr", "stdin", "stdout", "unix", "va_arg", "va_copy", "va_end", "va_start",
    // C: assert, ctype, fenv, math, setjmp, signal, stdio, stdlib, string, time, wide characters
    "abort", "abs", "acos", "acosf", "acosh", "acoshf", "aligned_alloc", "asctime", "asin", "asinf", "asinh", "asinhf", "at_quick_exit", "atan", "atan2", "atan2f", "atanf", "atanh", "atanhf", "atexit", "atof", "atoi", "atol",
    "atoll", "bsearch", "btowc", "calloc", "cbrt", "cbrtf", "ceil", "ceilf", "clearerr", "clock", "copysign", "copysignf", "cos", "cosf", "cosh", "coshf", "ctime", "difftime", "div", "erf", "erfc", "erfcf", "erff", "exit",
    "exp", "exp2", "exp2f", "expf", "expm1", "expm1f", "fabs", "fabsf", "fclose", "fdim", "fdimf", "feclearexcept", "fegetenv", "fegetround", "feof", "ferror", "fesetenv", "fesetround", "fflush", "fgetc", "fgetpos", "fgets",
    "fgetwc", "fgetws", "floor", "floorf", "fma", "fmaf", "fmax", "fmaxf", "fmin", "fminf", "fmod", "fmodf", "fopen", "fprintf", "fputc", "fputs", "fputwc", "fputws", "fread", "free", "freopen", "frexp", "frexpf", "fscanf",
    "fseek", "fsetpos", "ftell", "fwide", "fwprintf", "fwrite", "fwscanf", "getc", "getchar", "getenv", "gets", "getwc", "getwchar", "gmtime", "hypot", "hypotf", "ilogb", "ilogbf", "isalnum", "isalpha", "isblank", "iscntrl",
    "isdigit", "isgraph", "islower", "isprint", "ispunct", "isspace", "isupper", "iswalnum", "iswalpha", "iswdigit", "iswspace", "isxdigit", "labs", "ldexp", "ldexpf", "ldiv", "lgamma", "lgammaf", "llabs", "lldiv", "llrint",
    "llrintf", "llround", "llroundf", "localeconv", "localtime", "log", "log10", "log10f", "log1p", "log1pf", "log2", "log2f", "logb", "logbf", "logf", "longjmp", "lrint", "lrintf", "lround", "lroundf", "main", "malloc",
    "mblen", "mbrlen", "mbrtowc", "mbstowcs", "mbtowc", "memchr", "memcmp", "memcpy", "memmove", "memset", "mktime", "modf", "modff", "nan", "nanf", "nearbyint", "nearbyintf", "nextafter", "nextafterf", "perror", "pow", "powf",
    "printf", "putc", "putchar", "puts", "putwc", "putwchar", "qsort", "quick_exit", "raise", "rand", "realloc", "remainder", "remainderf", "remove", "remquo", "rename", "rewind", "rint", "rintf", "round", "roundf", "scalbln",
    "scalbn", "scalbnf", "scanf", "setbuf", "setjmp", "setlocale", "setvbuf", "signal", "sin", "sinf", "sinh", "sinhf", "snprintf", "sprintf", "sqrt", "sqrtf", "srand", "sscanf", "strcat", "strchr", "strcmp", "strcoll", "strcpy",
    "strcspn", "strerror", "strftime", "strlen", "strncat", "strncmp", "strncpy", "strpbrk", "strrchr", "strspn", "strstr", "strtod", "strtof", "strtok", "strtol", "strtold", "strtoll", "strtoul", "strtoull", "strxfrm",
    "swprintf", "swscanf", "system", "tan", "tanf", "tanh", "tanhf", "tgamma", "tgammaf", "time", "timespec_get", "tmpfile", "tmpnam", "tolower", "toupper", "towlower", "towupper", "trunc", "truncf", "ungetc", "vfprintf", "vfscanf",
    "vprintf", "vscanf", "vsnprintf", "vsprintf", "vsscanf", "wcscat", "wcschr", "wcscmp", "wcscpy", "wcslen", "wcsncpy", "wcsstr", "wcstol", "wcstombs", "wctomb", "wmemcpy", "wmemset", "wprintf", "wscanf",
    // the systems'
    "accept", "access", "alarm", "alloca", "bcmp", "bcopy", "bind", "brk", "bzero", "chdir", "chmod", "close", "closedir", "connect", "creat", "daemon", "dup", "dup2", "environ", "execv", "execve", "fcntl", "fdopen", "ffs", "fileno",
    "fork", "fstat", "fsync", "ftruncate", "getcwd", "getopt", "getpid", "gettimeofday", "index", "ioctl", "isatty", "itoa", "kill", "link", "listen", "lseek", "lstat", "mkdir", "mkstemp", "mmap", "mprotect", "munmap", "nanosleep",
    "open", "opendir", "pause", "pipe", "poll", "pread", "pwrite", "random", "read", "readdir", "readlink", "recv", "recvfrom", "rindex", "rmdir", "sbrk", "select", "send", "sendto", "shutdown", "sigaction", "sleep", "socket",
    "srandom", "stat", "strcasecmp", "strdup", "strlcpy", "strncasecmp", "strndup", "strnlen", "strsep", "symlink", "sync", "sysconf", "syscall", "tcgetattr", "tcsetattr", "truncate", "umask", "unlink", "usleep", "utime", "vfork",
    "wait", "waitpid", "write",
};

bool Names::taken_by_the_host(const std::string& name) { return std::find(std::begin(kWords), std::end(kWords), std::string_view(name)) != std::end(kWords); }

}  // namespace nue::legacy::sh::recomp
