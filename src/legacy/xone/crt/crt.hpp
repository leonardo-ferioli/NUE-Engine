// msvcr110: the C runtime of a title built with Visual C++ 2012. Written from the public documentation and compared with the behaviour of the library that comes
// with Windows programs (tests/legacy/xone/test_crt_windows.cpp); no code of Microsoft's is used. One file per part, each with its table of exports.
#pragma once
#include "nue_legacy/xone/bridge.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/system.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::xone::crt {

inline constexpr const char* kLibrary = "msvcr110.dll";
enum Errno : int { ENOENT_ = 2, EBADF_ = 9, ENOMEM_ = 12, EACCES_ = 13, EEXIST_ = 17, EINVAL_ = 22, EMFILE_ = 24, EDOM_ = 33, ERANGE_ = 34, EILSEQ_ = 42, STRUNCATE_ = 80 };
inline constexpr uint64_t kTruncate = ~0ull;                    // _TRUNCATE

int& error();                                                   // errno of the thread
// A parameter the documentation forbids: errno, the title's handler, and back. Without a handler the program stops, as on the console.
int invalid_parameter(X64Context& c, const char* function, int code = EINVAL_);

void* allocate(uint64_t bytes);
void release(void* p);

// printf. Writes at most `capacity` characters, without a terminator, and returns how many the whole text has; -1 when the format or a character is not valid.
template <class C> int64_t format(C* out, uint64_t capacity, const C* text, VarArgs args, bool* bad_format = nullptr);
extern template int64_t format<char>(char*, uint64_t, const char*, VarArgs, bool*);
extern template int64_t format<char16_t>(char16_t*, uint64_t, const char16_t*, VarArgs, bool*);

// strtod without its handling of errno: `end` is where the number stopped (== text when there is none).
template <class C> double parse_double(const C* text, const C** end, bool* range = nullptr);

void add_format(); void add_scan(); void add_string(); void add_convert(); void add_math(); void add_stdio(); void add_runtime(); void add_rtti(); void add_concurrency(); void add_tasks();
void add_cancellation();
void add_exports();
void run_exit_functions(X64Context& c);
void write_output(const void* data, uint64_t bytes);            // to standard output, as fwrite does
const std::vector<std::string>& argument_words();              // the command line, UTF-8; the first is the program

}  // namespace nue::legacy::xone::crt
#define NUE_CRT(name) NUE_XONE_EXPORT_AS("msvcr110.dll", #name, name, Done, "")
#define NUE_CRT_AS(exported, function, status, note) NUE_XONE_EXPORT_AS("msvcr110.dll", exported, function, status, note)
