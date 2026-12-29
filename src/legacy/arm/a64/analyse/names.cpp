#include "a64/analyse/names.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::arm::tool::a64::find {

// Those of the C library, of the C++ ABI and of libc++, and the end of nn::diag's assertions, which SDK code calls by thousands. A name that is missing costs nothing where a
// function's unwind record says how long it is; elsewhere the word behind the call is taken for code.
bool never_returns(std::string_view name) {
    static constexpr std::string_view kNames[] = {
        "abort", "exit", "_exit", "_Exit", "quick_exit", "pthread_exit", "thrd_exit", "longjmp", "_longjmp", "siglongjmp", "__assert_fail", "__assert_func", "__assert", "__stack_chk_fail", "__fortify_fail",
        "__libc_fatal", "unw_resume", "__unw_resume", "_Unwind_Resume", "__cxa_throw", "__cxa_rethrow", "__cxa_bad_cast", "__cxa_bad_typeid", "__cxa_throw_bad_array_new_length", "__cxa_call_unexpected",
        "__cxa_call_terminate", "__clang_call_terminate", "__cxa_pure_virtual", "__cxa_deleted_virtual", "_ZSt9terminatev", "_ZSt10unexpectedv", "_ZSt17rethrow_exceptionSt13exception_ptr",
        "_ZNSt3__121__throw_runtime_errorEPKc", "_ZNSt3__120__throw_system_errorEiPKc", "_ZNKSt3__120__vector_base_commonILb1EE20__throw_length_errorEv",
        "_ZNKSt3__120__vector_base_commonILb1EE20__throw_out_of_rangeEv", "_ZNKSt3__121__basic_string_commonILb1EE20__throw_length_errorEv",
        "_ZNKSt3__121__basic_string_commonILb1EE20__throw_out_of_rangeEv",
    };
    static constexpr std::string_view kBegin[] = {"_ZN2nn4diag6detail9AbortImpl", "_ZN2nn4diag6detail10VAbortImpl", "_ZSt17__throw_", "_ZSt16__throw_", "_ZSt18__throw_", "_ZSt19__throw_", "_ZSt20__throw_",
                                                  "_ZSt21__throw_", "_ZSt22__throw_", "_ZSt23__throw_", "_ZSt24__throw_", "_ZSt25__throw_", "_ZSt28__throw_"};
    return std::find(std::begin(kNames), std::end(kNames), name) != std::end(kNames) ||
           std::any_of(std::begin(kBegin), std::end(kBegin), [&](std::string_view b) { return name.substr(0, b.size()) == b; });
}

bool returns_twice(std::string_view name) {
    static constexpr std::string_view kNames[] = {"setjmp", "_setjmp", "sigsetjmp", "__sigsetjmp", "getcontext", "savectx", "unw_getcontext", "__unw_getcontext"};
    return std::find(std::begin(kNames), std::end(kNames), name) != std::end(kNames);
}

}  // namespace nue::legacy::arm::tool::a64::find
