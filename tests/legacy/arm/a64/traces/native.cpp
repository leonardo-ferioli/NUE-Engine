// The words of the recordings on this machine's own processor, when that is an ARM: the driver is then held against what it is about, and not only against the recompiler.
#include "a64/traces/traces.hpp"

#include <cstdio>
#include <cstdlib>

#if defined(__aarch64__) && defined(__linux__)
#include <cstddef>
#include <cstring>
#include <memory>
#include <sys/auxv.h>
#include <sys/mman.h>

namespace traces {
namespace {

constexpr uint32_t kRet = 0xD65F03C0;
constexpr uint64_t kFp = 1 << 0, kAsimd = 1 << 1;                                        // of AT_HWCAP

struct Code {
    uint8_t* at = nullptr;
    size_t bytes = 0;
    ~Code() { if (at) munmap(at, bytes); }
};

}  // namespace

extern "C" void traces_run_word(State* s, const void* function);
static_assert(offsetof(State, x0) == 64 && offsetof(State, nzcv) == 72);
__asm__(R"(
    .text
    .global traces_run_word
    .type traces_run_word, %function
traces_run_word:
    stp x29, x30, [sp, #-48]!
    stp x19, x20, [sp, #16]
    str x21, [sp, #32]
    mov x19, x0
    mov x20, x1
    mrs x21, fpcr
    msr fpcr, xzr
    ldp q0, q1, [x19]
    ldp q2, q3, [x19, #32]
    ldr x0, [x19, #64]
    msr nzcv, xzr
    blr x20
    mrs x9, nzcv
    msr fpcr, x21
    lsr x9, x9, #28
    str w9, [x19, #72]
    str x0, [x19, #64]
    stp q0, q1, [x19]
    stp q2, q3, [x19, #32]
    ldr x21, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #48
    ret
)");

Step on_this_processor(const std::vector<uint32_t>& words) {
    if ((getauxval(AT_HWCAP) & (kFp | kAsimd)) != (kFp | kAsimd)) { std::printf("this processor has no Advanced SIMD\n"); std::exit(77); }
    const auto code = std::make_shared<Code>();
    code->bytes = (words.size() * 8 + 0xFFFF) & ~size_t(0xFFFF);
    void* const at = mmap(nullptr, code->bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (at == MAP_FAILED) { std::printf("ERROR: no memory for the words\n"); std::exit(1); }
    code->at = static_cast<uint8_t*>(at);
    for (size_t k = 0; k < words.size(); ++k) {
        std::memcpy(code->at + k * 8, &words[k], 4);
        std::memcpy(code->at + k * 8 + 4, &kRet, 4);
    }
    if (mprotect(at, code->bytes, PROT_READ | PROT_EXEC)) { std::printf("ERROR: this system lets nobody run what was written\n"); std::exit(1); }
    __builtin___clear_cache(reinterpret_cast<char*>(code->at), reinterpret_cast<char*>(code->at) + code->bytes);
    return [code](uint32_t word, State& s) { traces_run_word(&s, code->at + size_t(word) * 8); };
}

}  // namespace traces
#else
traces::Step traces::on_this_processor(const std::vector<uint32_t>&) { std::printf("this is no Linux on ARM\n"); std::exit(77); }
#endif
