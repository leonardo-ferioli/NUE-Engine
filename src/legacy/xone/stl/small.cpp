// The library's odds and ends: what throws, names of errors, small objects and constants.
#include "crt/crt.hpp"
#include "stl/stl.hpp"

#include <cmath>
#include <iterator>
#include <limits>

namespace nue::legacy::xone::stl {
namespace {
using cxx::Std;
void bad_alloc(X64Context& c) { cxx::raise(c, Std::bad_alloc, "bad allocation"); }
void bad_function_call(X64Context& c) { cxx::raise(c, Std::bad_function_call, nullptr); }
template <Std W> void with_text(X64Context& c, const char* text) { cxx::raise(c, W, text); }
void regex_error(X64Context& c, int32_t code) {
    static constexpr const char* kTexts[] = {
        "regex_error(error_collate): The expression contained an invalid collating element name.", "regex_error(error_ctype): The expression contained an invalid character class name.",
        "regex_error(error_escape): The expression contained an invalid escaped character, or a trailing escape.", "regex_error(error_backref): The expression contained an invalid back reference.",
        "regex_error(error_brack): The expression contained mismatched [ and ].", "regex_error(error_paren): The expression contained mismatched ( and ).", "regex_error(error_brace): The expression contained mismatched { and }.",
        "regex_error(error_badbrace): The expression contained an invalid range in a { expression }.", "regex_error(error_range): The expression contained an invalid character range, such as [b-a] in most encodings.",
        "regex_error(error_space): There was insufficient memory to convert the expression into a finite state machine.", "regex_error(error_badrepeat): One of *?+{ was not preceded by a valid regular expression.",
        "regex_error(error_complexity): The complexity of an attempted match against a regular expression exceeded a pre-set level.",
        "regex_error(error_stack): There was insufficient memory to determine whether the regular expression could match the specified character sequence.", "regex_error(error_parse)", "regex_error(error_syntax)",
    };
    cxx::raise_regex(c, code, code >= 0 && code < int32_t(std::size(kTexts)) ? kTexts[code] : "regex_error");
}

struct Named { int32_t code; const char* name; };
constexpr Named kErrors[] = {
    {1, "operation not permitted"}, {2, "no such file or directory"}, {3, "no such process"}, {4, "interrupted"}, {5, "io error"},
    {6, "no such device or address"}, {7, "argument list too long"}, {8, "executable format error"}, {9, "bad file descriptor"},
    {10, "no child process"}, {11, "resource unavailable try again"}, {12, "not enough memory"}, {13, "permission denied"}, {14, "bad address"},
    {16, "device or resource busy"}, {17, "file exists"}, {18, "cross device link"}, {19, "no such device"}, {20, "not a directory"},
    {21, "is a directory"}, {22, "invalid argument"}, {23, "too many files open in system"}, {24, "too many files open"},
    {25, "inappropriate io control operation"}, {27, "file too large"}, {28, "no space on device"}, {29, "invalid seek"},
    {30, "read only file system"}, {31, "too many links"}, {32, "broken pipe"}, {33, "argument out of domain"}, {34, "result out of range"},
    {36, "resource deadlock would occur"}, {38, "filename too long"}, {39, "no lock available"}, {40, "function not supported"},
    {41, "directory not empty"}, {42, "illegal byte sequence"}, {100, "address in use"}, {101, "address not available"},
    {102, "address family not supported"}, {103, "connection already in progress"}, {104, "bad message"}, {105, "operation canceled"},
    {106, "connection aborted"}, {107, "connection refused"}, {108, "connection reset"}, {109, "destination address required"},
    {110, "host unreachable"}, {111, "identifier removed"}, {112, "operation in progress"}, {113, "already connected"},
    {114, "too many symbolic link levels"}, {115, "message size"}, {116, "network down"}, {117, "network reset"}, {118, "network unreachable"},
    {119, "no buffer space"}, {120, "no message available"}, {121, "no link"}, {122, "no message"}, {123, "no protocol option"},
    {124, "no stream resources"}, {125, "not a stream"}, {126, "not connected"}, {127, "state not recoverable"}, {128, "not a socket"},
    {129, "not supported"}, {130, "operation not supported"}, {132, "value too large"}, {133, "owner dead"}, {134, "protocol error"},
    {135, "protocol not supported"}, {136, "wrong protocol type"}, {137, "stream timeout"}, {138, "timed out"}, {139, "text file busy"},
    {140, "operation would block"},
};
constexpr Named kWindowsErrors[] = {
    {1, "function not supported"}, {2, "no such file or directory"}, {3, "no such file or directory"}, {4, "too many files open"},
    {5, "permission denied"}, {6, "invalid argument"}, {8, "not enough memory"}, {12, "permission denied"}, {14, "not enough memory"},
    {15, "no such device"}, {16, "permission denied"}, {17, "cross device link"}, {19, "permission denied"}, {20, "no such device"},
    {21, "resource unavailable try again"}, {25, "io error"}, {29, "io error"}, {30, "io error"}, {32, "permission denied"},
    {33, "no lock available"}, {39, "no space on device"}, {55, "no such device"}, {80, "file exists"}, {82, "permission denied"}, {110, "io error"},
    {111, "filename too long"}, {112, "no space on device"}, {123, "invalid argument"}, {131, "invalid argument"}, {142, "device or resource busy"},
    {145, "directory not empty"}, {170, "device or resource busy"}, {183, "file exists"}, {212, "no lock available"}, {267, "invalid argument"},
    {995, "operation canceled"}, {998, "permission denied"}, {1011, "io error"}, {1012, "io error"}, {1013, "io error"},
    {1237, "resource unavailable try again"}, {2401, "device or resource busy"}, {2404, "device or resource busy"}, {10004, "interrupted"},
    {10009, "bad_file_descriptor"}, {10013, "permission_denied"}, {10014, "bad_address"}, {10022, "invalid_argument"}, {10024, "too_many_files_open"},
    {10035, "operation_would_block"}, {10036, "operation_in_progress"}, {10037, "connection_already_in_progress"}, {10038, "not_a_socket"},
    {10039, "destination_address_required"}, {10040, "message_size"}, {10041, "wrong_protocol_type"}, {10042, "no_protocol_option"},
    {10043, "protocol_not_supported"}, {10045, "operation_not_supported"}, {10047, "address_family_not_supported"}, {10048, "address_in_use"},
    {10049, "address_not_available"}, {10050, "network_down"}, {10051, "network_unreachable"}, {10052, "network_reset"},
    {10053, "connection_aborted"}, {10054, "connection_reset"}, {10055, "no_buffer_space"}, {10056, "already_connected"}, {10057, "not_connected"},
    {10060, "timed_out"}, {10061, "connection_refused"}, {10063, "filename_too_long"}, {10065, "host_unreachable"},
};

template <const auto& Table> const char* name_of(int32_t code) { for (const Named& n : Table) if (n.code == code) return n.name; return nullptr; }

uint32_t next_async_id() { static std::atomic<uint32_t> last{0}; return last.fetch_add(1, std::memory_order_relaxed) + 1; }
bool uncaught_exception() { return false; }
double log_gamma(double x) { return std::lgamma(x); }

// setw and setprecision: a function of the library and its argument, for the program's operator<<.
struct Manipulator { uint64_t function; int64_t argument; };
void set_width(Base* s, int64_t n) { s->width = n; }
void set_precision(Base* s, int64_t n) { s->precision = n; }
Manipulator* setw(Manipulator* out, int64_t n) { *out = {host<&set_width>("std::setw"), n}; return out; }
Manipulator* setprecision(Manipulator* out, int64_t n) { *out = {host<&set_precision>("std::setprecision"), n}; return out; }

int64_t g_bad_offset = -1;
float g_infinity[2] = {std::numeric_limits<float>::infinity(), 0};
uint64_t g_placeholders[2] = {};

// Text order of the "C" locale: that of the bytes. The names of the locale's rules (_Collvec) are not read.
struct Collation { uint32_t page, unused; char16_t* locale; };
Collation* get_collation(Collation* out) { *out = {}; return out; }
template <class C> int32_t collate(const C* a, const C* a_end, const C* b, const C* b_end, const Collation*) {
    for (; a != a_end && b != b_end; ++a, ++b) if (*a != *b) { using U = std::make_unsigned_t<std::conditional_t<sizeof(C) == 1, int8_t, int16_t>>; return U(*a) < U(*b) ? -1 : 1; }
    return a == a_end ? (b == b_end ? 0 : -1) : 1;
}
template <class C> uint64_t transform(C* out, C* out_end, const C* from, const C* end, const Collation*) {
    const uint64_t n = uint64_t(end - from);
    if (n <= uint64_t(out_end - out) && n) std::memcpy(out, from, size_t(n) * sizeof(C));
    return n;
}
const Export kExports[] = {
    NUE_STL("?_Xbad_alloc@std@@YAXXZ", bad_alloc), NUE_STL("?_Xbad_function_call@std@@YAXXZ", bad_function_call), NUE_STL("?_Xlength_error@std@@YAXPEBD@Z", with_text<Std::length_error>),
    NUE_STL("?_Xout_of_range@std@@YAXPEBD@Z", with_text<Std::out_of_range>), NUE_STL("?_Xinvalid_argument@std@@YAXPEBD@Z", with_text<Std::invalid_argument>), NUE_STL("?_Xoverflow_error@std@@YAXPEBD@Z", with_text<Std::overflow_error>),
    NUE_STL("?_Xregex_error@std@@YAXW4error_type@regex_constants@1@@Z", regex_error), NUE_STL("?_Syserror_map@std@@YAPEBDH@Z", name_of<kErrors>), NUE_STL("?_Winerror_map@std@@YAPEBDH@Z", name_of<kWindowsErrors>),
    NUE_STL("?_GetNextAsyncId@details@Concurrency@@YAIXZ", next_async_id), NUE_STL_AS("?uncaught_exception@std@@YA_NXZ", uncaught_exception, Done, "always false"),
    NUE_STL("?_XLgamma@std@@YANN@Z", log_gamma), NUE_STL("?setw@std@@YA?AU?$_Smanip@_J@1@_J@Z", setw), NUE_STL("?setprecision@std@@YA?AU?$_Smanip@_J@1@_J@Z", setprecision),
    NUE_STL_DATA("?_BADOFF@std@@3_JB", &g_bad_offset), NUE_STL_DATA("_FInf", &g_infinity), NUE_STL_DATA("?_1@placeholders@std@@3V?$_Ph@$00@2@A", &g_placeholders[0]), NUE_STL_DATA("?_2@placeholders@std@@3V?$_Ph@$01@2@A", &g_placeholders[1]),
    NUE_STL("_Getcoll", get_collation), NUE_STL("_Strcoll", collate<char>), NUE_STL("_Wcscoll", collate<char16_t>), NUE_STL("_Strxfrm", transform<char>), NUE_STL("_Wcsxfrm", transform<char16_t>),
};
}  // namespace
void add_small() { add_library(kLibrary, kExports, std::size(kExports)); }
void add_exports() { add_small(); add_containers(); add_queue(); add_locale(); add_buffers(); add_streams(); add_numbers(); add_console(); }
}  // namespace nue::legacy::xone::stl
