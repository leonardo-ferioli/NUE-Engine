// Calls that never come back (program.h): what follows one is padding or another function, and reading it as code makes blocks that do not exist.
//
// Known by name: the imports below and Config::no_return_names. Known by address: Config::no_return. Deduced: a function whose every path ends in such a call
// (mark_no_return, package x64-analyse-control; until then only what is listed is known).
#include "program.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace nue::x64recomp {
namespace {

// Names as the images have them. The reader of PlayStation 4 images gives imports by the hash of their name (NID), so the names are hashed there and compared here.
constexpr std::string_view kNames[] = {
    "abort", "exit", "_exit", "_Exit", "quick_exit", "terminate", "longjmp", "siglongjmp", "_longjmp",
    "_CxxThrowException", "RaiseFailFastException", "ExitProcess", "ExitThread", "FatalAppExitA", "_invoke_watson", "_invalid_parameter_noinfo_noreturn", "_purecall", "?terminate@@YAXXZ",
    "?_Xbad_alloc@std@@YAXXZ", "?_Xlength_error@std@@YAXPEBD@Z", "?_Xout_of_range@std@@YAXPEBD@Z", "?_Xinvalid_argument@std@@YAXPEBD@Z", "?_Xoverflow_error@std@@YAXPEBD@Z",
    "?_Xbad_function_call@std@@YAXXZ", "__cxa_throw", "__cxa_rethrow", "__cxa_bad_cast", "__cxa_bad_typeid", "__cxa_pure_virtual", "__cxa_call_unexpected", "__cxa_throw_bad_array_new_length",
    "__clang_call_terminate", "_Unwind_Resume", "_Unwind_Resume_or_Rethrow", "__stack_chk_fail", "__assert_fail", "__assert", "_ZSt9terminatev",
};

bool named(const Program& program, const std::string& name) {
    const auto& more = program.config.no_return_names;
    return std::find(std::begin(kNames), std::end(kNames), name) != std::end(kNames) || std::find(more.begin(), more.end(), name) != more.end();
}

}  // namespace

bool never_returns(const Program& program, const Step& call) {
    if (call.import) return named(program, call.import->name);
    if (call.target == kNone) return false;
    const auto& listed = program.config.no_return;
    if (std::find(listed.begin(), listed.end(), call.target) != listed.end()) return true;
    const Function* f = program.function_at(call.target);
    return f && f->no_return;
}

void mark_no_return(Program&) {}

}  // namespace nue::x64recomp
