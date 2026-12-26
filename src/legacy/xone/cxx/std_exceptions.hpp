// The classes of <exception>, <stdexcept>, <typeinfo>, <functional>, <regex> and <ios> that the libraries throw, as objects of the title.
#pragma once
#include "cxx/types.hpp"

namespace nue::legacy::xone::cxx {

struct Exception { const uint64_t* vtable; const char* text; bool owned; };        // std::exception and the ones that add nothing
static_assert(sizeof(Exception) == 24);
struct RegexError : Exception { int32_t code; int32_t unused; };
struct ErrorCode { int32_t value; int32_t unused; const void* category; };
struct SystemError : Exception { ErrorCode code; };
static_assert(sizeof(RegexError) == 32 && sizeof(SystemError) == 40);

enum class Std : uint8_t {
    exception, bad_exception, bad_alloc, bad_cast, bad_typeid, bad_function_call, logic_error, length_error, out_of_range, invalid_argument, runtime_error, overflow_error, regex_error, system_error, failure,
    invalid_operation, task_canceled, invalid_multiple_scheduling,          // of Concurrency
    count
};
const uint64_t* table_of(Std which);                            // its virtual functions
Exception* construct(Exception* e, Std which, const char* text);        // keeps a copy; null: no text of its own
Exception* construct_static(Exception* e, Std which, const char* text); // keeps the pointer
Exception* copy(Exception* e, Std which, const Exception* from);
void destroy(Exception* e);

[[noreturn]] void raise(X64Context& c, Std which, const char* text);
[[noreturn]] void raise_regex(X64Context& c, int32_t code, const char* text);
[[noreturn]] void raise_failure(X64Context& c, const char* text, const ErrorCode& code);

}  // namespace nue::legacy::xone::cxx
