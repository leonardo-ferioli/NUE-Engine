// Calls that never come back (program.h): what follows one is padding or another function, and reading it as code makes blocks that do not exist.
//
// Known by name: the imports below and Config::no_return_names, also through a function that only jumps to the import. Known by address: Config::no_return.
// Deduced: a function whose every path ends in a trap or in such a call (mark_no_return).
#include "uses.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace nue::x64recomp {
namespace {

// The names as the images have them. PlayStation 4's give a hash of the name; the reader puts the name in its place where it is one of these.
constexpr std::string_view kNames[] = {
    "abort", "exit", "_exit", "_Exit", "quick_exit", "terminate", "longjmp", "siglongjmp", "_longjmp", "_CxxThrowException", "RaiseFailFastException",
    "ExitProcess", "ExitThread", "FreeLibraryAndExitThread", "FatalAppExitA", "FatalAppExitW", "FatalExit", "RtlFailFast", "_invoke_watson",
    "_invalid_parameter_noinfo_noreturn", "_purecall", "_endthread", "_endthreadex", "_amsg_exit", "__fastfail", "__report_gsfailure", "__std_terminate",
    "?terminate@@YAXXZ", "?_Xbad_alloc@std@@YAXXZ", "?_Xlength_error@std@@YAXPEBD@Z", "?_Xout_of_range@std@@YAXPEBD@Z",
    "?_Xinvalid_argument@std@@YAXPEBD@Z", "?_Xoverflow_error@std@@YAXPEBD@Z", "?_Xruntime_error@std@@YAXPEBD@Z", "?_Xbad_function_call@std@@YAXXZ",
    "?_Throw_C_error@std@@YAXH@Z", "?_Throw_Cpp_error@std@@YAXH@Z", "?_Xregex_error@std@@YAXW4error_type@regex_constants@1@@Z", "__cxa_throw",
    "__cxa_rethrow", "__cxa_bad_cast", "__cxa_bad_typeid", "__cxa_pure_virtual", "__cxa_deleted_virtual", "__cxa_call_unexpected",
    "__cxa_throw_bad_array_new_length", "__clang_call_terminate", "_Unwind_Resume", "_Unwind_Resume_or_Rethrow", "__stack_chk_fail", "__assert_fail",
    "__assert", "__assert13", "_ZSt9terminatev", "_ZSt10unexpectedv", "_ZSt11_Xbad_allocv", "_ZSt14_Xlength_errorPKc", "_ZSt14_Xout_of_rangePKc",
    "_ZSt18_Xinvalid_argumentPKc", "pthread_exit", "scePthreadExit", "thr_exit",
};

// A handler of which nobody knows where it goes on in the function: it can come back after all. Only Windows' tables name one without saying more.
bool catches_unknown(const Image& image, const Function& f) {
    if (image.format != ImageFormat::Pe || !f.resume.empty()) return false;
    const UnwindFunction* u = unwind_at(image, f.rva);
    uint8_t version_and_flags = 0;
    return u && u->handler_data != kNone && image.read(u->handler_data, version_and_flags) && (version_and_flags >> 3 & 1);
}

// Whether every path ends in something that never comes back. A function that does not end at all, a loop, is not one: nothing is behind its calls that could
// be wrong, and a mistake here takes code away.
bool never_comes_back(const Program& program, const Function& f) {
    if (f.no_return || !f.host_symbol.empty() || f.steps.empty() || f.unreadable) return false;
    bool ends = false;
    for (const Step& s : f.steps) {
        switch (s.flow) {
        case Flow::Return: return false;
        case Flow::TailIndirect:
            if (!s.import || !never_returns(program, s.import->name)) return false;
            ends = true;
            break;
        case Flow::Switch:
            if (const JumpTable* t = table_of(f, s.rva); !t || !t->bounded) return false;
            break;
        case Flow::Stop: case Flow::TailCall: ends = true; break;
        case Flow::Call: case Flow::CallIndirect: ends = ends || !s.returns; break;
        default: break;
        }
    }
    each_use(f, [&](uint64_t rva, const Step& s) {
        if (s.flow == Flow::Call && rva == s.target && rva != s.next()) return;            // it comes back, or the step says that it does not
        const Function* g = program.function_at(rva);
        ends = ends && g && g->no_return;
    });
    return ends && !catches_unknown(program.image, f);
}

}  // namespace

bool never_returns(const Program& program, const std::string& import) {
    const auto& more = program.config.no_return_names;
    return std::find(std::begin(kNames), std::end(kNames), import) != std::end(kNames) || std::find(more.begin(), more.end(), import) != more.end();
}

bool never_returns(const Program& program, const Step& call) {
    if (call.import) return never_returns(program, call.import->name);
    if (call.target == kNone) return false;
    const auto& listed = program.config.no_return;
    if (std::find(listed.begin(), listed.end(), call.target) != listed.end()) return true;
    const Function* f = program.function_at(call.target);
    return f && f->no_return;
}

void mark_no_return(Program& program) {
    // A round goes over the whole image once and then follows the callers of what it found; the last round finds nothing.
    for (bool again = true; again;) {
        const Users users(program);
        std::vector<uint64_t> marked;
        for (auto& [rva, f] : program.functions)
            if (never_comes_back(program, f)) { f.no_return = true; marked.push_back(rva); }
        again = !marked.empty();
        while (!marked.empty()) {
            std::vector<uint64_t> callers, changed;
            for (const uint64_t rva : marked) users.each(rva, [&](uint64_t user) { callers.push_back(user); });
            std::sort(callers.begin(), callers.end());
            callers.erase(std::unique(callers.begin(), callers.end()), callers.end());
            const auto is_new = [&](const Step& s) { return s.flow == Flow::Call && s.returns && never_returns(program, s); };
            for (const uint64_t rva : callers)
                if (const Function* f = program.function_at(rva); f && std::any_of(f->steps.begin(), f->steps.end(), is_new)) changed.push_back(rva);
            rebuild_functions(program, changed);
            marked.clear();
            for (const uint64_t rva : callers)
                if (Function* f = program.function_at(rva); f && never_comes_back(program, *f)) { f->no_return = true; marked.push_back(rva); }
        }
    }
}

}  // namespace nue::x64recomp
