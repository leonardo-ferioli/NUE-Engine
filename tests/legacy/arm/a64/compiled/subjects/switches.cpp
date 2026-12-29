// Jump tables, dense and with holes, and what a compiler makes of them: a small machine that runs a program, words that a switch tells apart, and a machine of states.
#include "subject.hpp"

namespace {

enum Op : uint8_t { kPush, kAdd, kSub, kMul, kDup, kSwap, kDrop, kLess, kJump, kJumpIf, kLoad, kStore, kCall, kReturn, kSay, kEnd };
// Prints the primes below 60: for i in 2..59, no j in 2..i-1 with i % j == 0. There is no division, so it subtracts.
constexpr int8_t kProgram[] = {
    kPush, 2, kStore, 0,                                                                // 0: i = 2
    kLoad, 0, kPush, 60, kLess, kJumpIf, 13, kEnd, kEnd,                                // 4: while i < 60
    kPush, 2, kStore, 1,                                                                // 13: j = 2
    kLoad, 1, kLoad, 0, kLess, kJumpIf, 29, kLoad, 0, kSay, kJump, 57,                  // 17: if j == i, it is prime
    kLoad, 0, kStore, 2,                                                                // 29: r = i
    kLoad, 2, kLoad, 1, kLess, kJumpIf, 49,                                             // 33: while r >= j
    kLoad, 2, kLoad, 1, kSub, kStore, 2, kJump, 33,                                     // 40: r -= j
    kLoad, 2, kPush, 0, kSwap, kLess, kJumpIf, 66,                                      // 49: if 0 < r, the next j; else i is no prime
    kLoad, 0, kPush, 1, kAdd, kStore, 0, kJump, 4,                                      // 57: ++i
    kLoad, 1, kPush, 1, kAdd, kStore, 1, kJump, 17,                                     // 66: ++j
};
NOINLINE uint32_t interpret(const int8_t* program, Sum& sum) {
    int32_t stack[32], cells[8] = {};
    uint32_t top = 0, steps = 0;
    for (const int8_t* p = program;; ++steps) {
        if (steps > 100000) return steps;
        switch (*p++) {
            case kPush: stack[top++] = *p++; break;
            case kAdd: --top; stack[top - 1] += stack[top]; break;
            case kSub: --top; stack[top - 1] -= stack[top]; break;
            case kMul: --top; stack[top - 1] *= stack[top]; break;
            case kDup: stack[top] = stack[top - 1]; ++top; break;
            case kSwap: { const int32_t t = stack[top - 1]; stack[top - 1] = stack[top - 2]; stack[top - 2] = t; break; }
            case kDrop: --top; break;
            case kLess: --top; stack[top - 1] = stack[top - 1] < stack[top]; break;
            case kJump: p = program + *p; break;
            case kJumpIf: p = stack[--top] ? program + *p : p + 1; break;
            case kLoad: stack[top++] = cells[*p++ & 7]; break;
            case kStore: cells[*p++ & 7] = stack[--top]; break;
            case kCall: case kReturn: return 0;
            case kSay: sum.add(uint64_t(uint32_t(stack[--top]))); say("%d ", stack[top]); break;
            case kEnd: return steps;
            default: return ~0u;
        }
    }
}

NOINLINE uint32_t with_holes(uint32_t v) {
    switch (v) {
        case 0: return 5;
        case 1: case 2: case 3: return v * 7;
        case 5: return 99;
        case 9: return v << 9;
        case 10: case 11: return ~v;
        case 40: return 1;
        case 41: return 3;
        case 42: return 7;
        case 43: return 12;
        case 44: return 90;
        case 1000: return 2;
        case 100000: return 4;
        case 0xFFFFFFFF: return 6;
        default: return v ^ 0x5A;
    }
}
NOINLINE const char* name_of(int64_t v) {                                               // a table of values, and no jump
    switch (v) {
        case -2: return "minus two";
        case -1: return "minus one";
        case 0: return "zero";
        case 1: return "one";
        case 2: return "two";
        case 3: return "three";
        case 4: return "four";
        default: return "many";
    }
}
NOINLINE uint32_t words(const char* text) {                                             // states: outside, a word, a number, a quoted text
    enum { Outside, Word, Number, Quoted } state = Outside;
    uint32_t count[4] = {}, sum = 0;
    for (; *text; ++text) {
        const char c = *text;
        switch (state) {
            case Outside:
                if ((c >= 'a' && c <= 'z') || c == '_') state = Word, ++count[1];
                else if (c >= '0' && c <= '9') state = Number, ++count[2], sum = uint32_t(c - '0');
                else if (c == '"') state = Quoted, ++count[3];
                break;
            case Word:
                if (!((c >= 'a' && c <= 'z') || c == '_')) state = Outside;
                break;
            case Number:
                if (c >= '0' && c <= '9') sum = sum * 10 + uint32_t(c - '0');
                else state = Outside, count[0] += sum;
                break;
            case Quoted:
                if (c == '"') state = Outside;
                break;
        }
    }
    return count[0] * 1000 + count[1] * 100 + count[2] * 10 + count[3];
}

}  // namespace

SUBJECT(switches) {
    Sum said_numbers;
    const uint32_t steps = interpret(kProgram, said_numbers);
    say("in %u steps, %lx\n", steps, said_numbers.value);
    Sum holes;
    for (uint32_t v = 0; v < 64; ++v) holes.add(uint64_t(with_holes(v)));
    for (const uint32_t v : {999u, 1000u, 1001u, 99999u, 100000u, 100001u, 0xFFFFFFFEu, 0xFFFFFFFFu}) holes.add(uint64_t(with_holes(v)));
    say("holes %lx\n", holes.value);
    for (int64_t v = -3; v < 6; ++v) say("%s, ", name_of(hidden(v)));
    say("\n%u\n", words("a few words, 12 and 340 numbers \"and 5 quoted\" x1 _y 7;"));
}
