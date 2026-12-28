// On a Linux machine with an ARM processor the words themselves are run: then the results that cases.inc expects are the processor's, and not only those of a model.
#include "a64/scalar/run.hpp"

namespace a64_run {

#if defined(__aarch64__) && defined(__linux__)

extern "C" void a64_run_words(a64_cases::State* s, uint64_t function);
// x19 to x21 are not touched by any word of the cases. The state's fields: x at 0, sp at 64, nzcv at 72, v at 80.
__asm__(R"(
    .text
    .global a64_run_words
    .type a64_run_words, %function
a64_run_words:
    stp x29, x30, [sp, #-48]!
    stp x19, x20, [sp, #16]
    str x21, [sp, #32]
    mov x19, x0
    mov x20, x1
    mov x21, sp
    ldr x9, [x19, #72]
    lsl x9, x9, #28
    msr nzcv, x9
    ldp q0, q1, [x19, #80]
    ldp q2, q3, [x19, #112]
    ldr x9, [x19, #64]
    mov sp, x9
    ldp x0, x1, [x19]
    ldp x2, x3, [x19, #16]
    ldp x4, x5, [x19, #32]
    ldp x6, x7, [x19, #48]
    blr x20
    mrs x10, nzcv
    mov x9, sp
    mov sp, x21
    stp x0, x1, [x19]
    stp x2, x3, [x19, #16]
    stp x4, x5, [x19, #32]
    stp x6, x7, [x19, #48]
    str x9, [x19, #64]
    lsr x10, x10, #28
    str x10, [x19, #72]
    stp q0, q1, [x19, #80]
    stp q2, q3, [x19, #112]
    ldr x21, [sp, #32]
    ldp x19, x20, [sp, #16]
    ldp x29, x30, [sp], #48
    ret
)");

bool on_this_processor(const std::filesystem::path& folder) {
    using namespace a64_cases;
    static Guest g(folder);
    g.place(kImage);
    uint64_t* const memory = reinterpret_cast<uint64_t*>(map_at(kWindow, 0x1000));
    if (!memory || mprotect(reinterpret_cast<void*>(kImage), Guest::kBytes, PROT_READ | PROT_EXEC)) return false;
    __builtin___clear_cache(reinterpret_cast<char*>(kImage), reinterpret_cast<char*>(kImage) + Guest::kBytes);
    uint32_t offset = kFirst, wrong = 0;
    for (uint32_t index = 0; index < kCaseCount; ++index) {
        const Case& what = kCases[index];
        bool right = false;
        for (uint32_t again = 0; again < 4 && !right; ++again) {                    // a store exclusive may fail for no reason
            uint64_t total = 0;
            for (uint32_t turn = 0; turn < kInputs; ++turn) {
                State s = start(index, turn);
                std::memcpy(memory, s.memory, sizeof s.memory);
                a64_run_words(&s, kImage + offset);
                std::memcpy(s.memory, memory, sizeof s.memory);
                total = total * 0x9E3779B97F4A7C15ull + s.hash();
            }
            right = total == what.hash;
        }
        if (!right) std::printf("case %u, %s: %08x is something else for this processor\n", index, what.name, what.words[0]), ++wrong;
        offset += word_count(what) * 4;
    }
    std::printf("%u functions, %u other results\n", kCaseCount, wrong);
    return !wrong;
}

#else
bool on_this_processor(const std::filesystem::path&) { std::printf("this is no Linux on ARM\n"); std::exit(77); }
#endif

}  // namespace a64_run
