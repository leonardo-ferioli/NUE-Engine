#include "oracle.hpp"

namespace oracle {

static_assert(__builtin_offsetof(Board, host_esp) == 0x230 && __builtin_offsetof(Board, target) == 0x234 && __builtin_offsetof(State, eflags) == 0x20 && __builtin_offsetof(State, fx) == 0x30);
#define AT(offset) [at_##offset] "i"(kBoard + 0x##offset)
#define IN(offset) "%c[at_" #offset "]"

[[gnu::naked, gnu::noinline, gnu::used]] void enter() {
    __asm__("pushal\n pushfl\n movl %%esp, " IN(230) "\n"
            "fxrstor " IN(030) "\n"
            "pushl " IN(020) "\n popfl\n"                              // nothing below touches a flag
            "movl " IN(000) ", %%eax\n movl " IN(004) ", %%ecx\n movl " IN(008) ", %%edx\n movl " IN(00C) ", %%ebx\n"
            "movl " IN(014) ", %%ebp\n movl " IN(018) ", %%esi\n movl " IN(01C) ", %%edi\n movl " IN(010) ", %%esp\n"
            "jmp *" IN(234) "\n"
            : : AT(230), AT(030), AT(020), AT(000), AT(004), AT(008), AT(00C), AT(010), AT(014), AT(018), AT(01C), AT(234));
}

// Neither fxsave nor fninit waits for an exception that is pending.
[[gnu::naked, gnu::noinline, gnu::used]] void leave_case() {
    __asm__("movl %%esp, " IN(010) "\n movl " IN(230) ", %%esp\n"
            "pushfl\n popl " IN(020) "\n"
            "movl %%eax, " IN(000) "\n movl %%ecx, " IN(004) "\n movl %%edx, " IN(008) "\n movl %%ebx, " IN(00C) "\n"
            "movl %%ebp, " IN(014) "\n movl %%esi, " IN(018) "\n movl %%edi, " IN(01C) "\n"
            "fxsave " IN(030) "\n fninit\n popfl\n popal\n ret\n"
            : : AT(230), AT(030), AT(020), AT(000), AT(004), AT(008), AT(00C), AT(010), AT(014), AT(018), AT(01C));
}

}  // namespace oracle
