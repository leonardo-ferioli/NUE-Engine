// What a title says to whoever develops it: lines for the debugger's console, and the errors it stops itself with.
#include "process/format.hpp"
#include "process/functions.hpp"

#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

#include "nue/core.h"

#include <string>
#include <string_view>

namespace nue::legacy::ps4::system::process {
namespace {

// The text comes in pieces and with its own ends of line; the log has whole lines. A line that waits for its end waits in the thread that writes it.
void say(std::string_view text) {
    thread_local std::string line;
    for (const char c : text) {
        if (c != '\n' && c != '\r' && line.size() < 1000) { line += c; continue; }
        if (!line.empty()) NUE_LOGI("title", "%s", line.c_str());
        line.clear();
        if (c != '\n' && c != '\r') line += c;
    }
}

std::string caller(X64Context& c) {
    char place[128];
    return x64::describe(x64_load_plain<uint64_t>(c.r[RSP]), place, sizeof place);
}

// The functions that are running, innermost first, by the chain of saved rbp. Functions compiled without one are not in it.
void log_calls(X64Context& c, const char* why) {
    const Thread& t = current_thread();
    NUE_LOGI("title", "%s: \"%s\" in %s", why, t.name, caller(c).c_str());
    uint64_t frame = c.r[RBP];
    for (int depth = 0; depth < 64 && frame % 8 == 0 && frame >= c.r[RSP] && t.stack_high >= 16 && frame <= t.stack_high - 16; ++depth) {
        const uint64_t back = x64_load_plain<uint64_t>(frame + 8), next = x64_load_plain<uint64_t>(frame);
        char place[128];
        if (!module_at(back)) break;
        NUE_LOGI("title", "  from %s", x64::describe(back, place, sizeof place));
        if (next <= frame) break;
        frame = next;
    }
}

// Titles call this when something is wrong that they cannot go on from. Three of the numbers are warnings of the graphics libraries, and there the console goes on too.
int32_t stop_or_warn(X64Context& c, uint32_t error, uint64_t reserved) {
    if (reserved) return kernel_error(kEINVAL);
    if (error == 0xA0020007 || error == 0xA002000C || error == 0xA002000D) {
        NUE_LOGW("title", "the title raises %08x, a warning, in %s", error, caller(c).c_str());
        return 0;
    }
    log_calls(c, "the title gives up");
    x64::fatal("the title stops itself with error %08x (sceKernelDebugRaiseException, called from %s)", error, caller(c).c_str());
}

}  // namespace

int32_t sceKernelDebugOutText(int32_t, const char* text) {
    if (!text) return kernel_error(kEFAULT);
    say(text);
    return 0;
}

int32_t sceKernelPrintf(const char* text, VarArgs arguments) {
    if (!text) return kernel_error(kEFAULT);
    const std::string all = format(text, arguments);
    say(all);
    return int32_t(all.size());
}

int32_t sceKernelDebugRaiseException(X64Context& c, uint32_t error, uint64_t reserved) { return stop_or_warn(c, error, reserved); }
int32_t sceKernelDebugRaiseExceptionOnReleaseMode(X64Context& c, uint32_t error, uint64_t reserved) { return stop_or_warn(c, error, reserved); }

void sceKernelPrintBacktraceWithModuleInfo(X64Context& c) { log_calls(c, "calls"); }
void sceKernelInternalHeapPrintBacktraceWithModuleInfo(X64Context& c) { log_calls(c, "calls of a heap that found something wrong"); }

void stack_check_failed(X64Context& c) {
    log_calls(c, "a function wrote past its variables");
    x64::fatal("stack overflow: a function of the title wrote over the canary of its frame (__stack_chk_fail, called from %s)", caller(c).c_str());
}

}  // namespace nue::legacy::ps4::system::process
