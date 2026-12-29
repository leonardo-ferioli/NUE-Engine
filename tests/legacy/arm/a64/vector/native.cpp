// On a Linux machine with an ARM processor the words themselves are run, with the guest's FPCR in the processor's: the model has to say what the processor says, results,
// saturation and the flags of floating point. Every word of the guest is one of ARMv8.0 and its cryptographic extension; a machine without that skips the test.
#include "a64/vector/run.hpp"

#if defined(__aarch64__) && defined(__linux__)
#include <cstddef>
#include <cstring>
#include <sys/auxv.h>
#include <sys/mman.h>

namespace vector_test {

extern "C" void vector_run_words(State* s, const void* function);
static_assert(offsetof(State, x) == 128 && offsetof(State, fpcr) == 160 && offsetof(State, fpsr) == 168);
__asm__(R"(
    .text
    .global vector_run_words
    .type vector_run_words, %function
vector_run_words:
    stp x29, x30, [sp, #-48]!
    stp x19, x20, [sp, #16]
    str x21, [sp, #32]
    mov x19, x0
    mov x20, x1
    mrs x21, fpcr
    ldr x10, [x19, #160]
    msr fpcr, x10
    ldr x10, [x19, #168]
    msr fpsr, x10
    ldp q0, q1, [x19]
    ldp q2, q3, [x19, #32]
    ldp q4, q5, [x19, #64]
    ldp q6, q31, [x19, #96]
    ldp x0, x1, [x19, #128]
    ldp x2, x3, [x19, #144]
    blr x20
    mrs x10, fpsr
    msr fpcr, x21
    str x10, [x19, #168]
    stp x0, x1, [x19, #128]
    stp x2, x3, [x19, #144]
    stp q0, q1, [x19]
    stp q2, q3, [x19, #32]
    stp q4, q5, [x19, #64]
    stp q6, q31, [x19, #96]
    ldr x21, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #48
    ret
)");

bool on_this_processor(bool numbers_only) {
    if ((getauxval(AT_HWCAP) & 0x78) != 0x78) { std::printf("this processor has no aes, pmull, sha1 and sha2\n"); std::exit(77); }
    const std::vector<uint32_t>& all = words().here;
    const size_t bytes = (kFirst + all.size() * 8 + 0xFFFF) & ~size_t(0xFFFF);
    uint8_t* const code = static_cast<uint8_t*>(mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (code == MAP_FAILED) return false;
    for (size_t k = 0; k < all.size(); ++k) {
        std::memcpy(code + kFirst + k * 8, &all[k], 4);
        std::memcpy(code + kFirst + k * 8 + 4, &kRet, 4);
    }
    if (mprotect(code, bytes, PROT_READ | PROT_EXEC)) return false;
    __builtin___clear_cache(reinterpret_cast<char*>(code), reinterpret_cast<char*>(code) + bytes);
    const Tally t = hold_against_model(numbers_only, ~uint64_t(0), [](uint64_t) {}, [&](uint32_t address, State& s) {
        const uint64_t here = uint64_t(reinterpret_cast<uintptr_t>(s.memory));
        s.x[2] += here;
        vector_run_words(&s, code + address);
        s.x[2] -= here;
    });
    munmap(code, bytes);
    return !t.wrong && t.functions > (numbers_only ? 250u : 1800u);
}

}  // namespace vector_test
#else
bool vector_test::on_this_processor(bool) { std::printf("this is no Linux on ARM\n"); std::exit(77); }
#endif
