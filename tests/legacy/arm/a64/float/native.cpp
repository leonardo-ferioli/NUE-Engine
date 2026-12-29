// On a Linux machine with an ARM processor the words themselves are run, with the guest's FPCR in the processor's: the model has to say what the processor says, results and
// cumulative flags. That processor is a later one than the Cortex-A57; what this manual leaves to each processor is not asked for.
#include "a64/float/run.hpp"

#if defined(__aarch64__) && defined(__linux__)
#include <cstddef>
#include <cstring>
#include <sys/mman.h>

namespace float_test {

extern "C" void float_run_words(State* s, const void* function);
static_assert(offsetof(State, x) == 64 && offsetof(State, nzcv) == 80 && offsetof(State, fpcr) == 88 && offsetof(State, fpsr) == 96);
__asm__(R"(
    .text
    .global float_run_words
    .type float_run_words, %function
float_run_words:
    stp x29, x30, [sp, #-48]!
    stp x19, x20, [sp, #16]
    str x21, [sp, #32]
    mov x19, x0
    mov x20, x1
    mrs x21, fpcr
    ldp x9, x10, [x19, #80]
    lsl x9, x9, #28
    msr fpcr, x10
    msr fpsr, xzr
    ldp q0, q1, [x19]
    ldp q2, q3, [x19, #32]
    ldp x0, x1, [x19, #64]
    msr nzcv, x9
    blr x20
    mrs x9, nzcv
    mrs x10, fpsr
    msr fpcr, x21
    lsr x9, x9, #28
    str x9, [x19, #80]
    str x10, [x19, #96]
    stp x0, x1, [x19, #64]
    stp q0, q1, [x19]
    stp q2, q3, [x19, #32]
    ldr x21, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #48
    ret
)");

bool on_this_processor(bool of_sequences) {
    uint8_t* const code = static_cast<uint8_t*>(mmap(nullptr, kHand, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (code == MAP_FAILED) return false;
    for (const Called& f : functions(of_sequences)) {
        std::memcpy(code + f.address, f.words.data(), f.words.size() * 4);
        std::memcpy(code + f.address + f.words.size() * 4, &kRet, 4);
    }
    if (mprotect(code, kHand, PROT_READ | PROT_EXEC)) return false;
    __builtin___clear_cache(reinterpret_cast<char*>(code), reinterpret_cast<char*>(code) + kHand);
    const Tally t = hold_against_model(of_sequences, true, [](uint64_t) {}, [&](const Called& f, State& s) { float_run_words(&s, code + f.address); });
    munmap(code, kHand);
    return !t.wrong && t.functions > 400 && t.questions > (of_sequences ? 2500000u : 10000000u);
}

}  // namespace float_test
#else
bool float_test::on_this_processor(bool) { std::printf("this is no Linux on ARM\n"); std::exit(77); }
#endif
