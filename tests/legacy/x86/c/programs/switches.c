// Jump tables: an interpreter whose switch is dense, one over characters with holes and shared cases, one that falls through, and one so sparse that it is a tree of
// comparisons.
#include "programs.h"

enum { HALT, PUSH, ADD, SUB, MUL, DIV, MOD, AND, OR, XOR, SHL, SHR, NEG, NOT, DUP, SWAP, DROP, LOAD, STORE, JUMP, JZERO, LESS, EQUAL, PRINT, CALL, RETURN };

static APART i32 interpret(const short* code, i32 limit) {
    i32 stack[64], frames[16], memory[16] = {0};
    i32 sp = 0, fp = 0, pc = 0, steps = 0;
    while (steps++ < limit) {
        const short op = code[pc++];
        switch (op) {
        case HALT: return steps;
        case PUSH: stack[sp++] = code[pc++]; break;
        case ADD: --sp; stack[sp - 1] += stack[sp]; break;
        case SUB: --sp; stack[sp - 1] -= stack[sp]; break;
        case MUL: --sp; stack[sp - 1] *= stack[sp]; break;
        case DIV: --sp; stack[sp - 1] /= stack[sp]; break;
        case MOD: --sp; stack[sp - 1] %= stack[sp]; break;
        case AND: --sp; stack[sp - 1] &= stack[sp]; break;
        case OR: --sp; stack[sp - 1] |= stack[sp]; break;
        case XOR: --sp; stack[sp - 1] ^= stack[sp]; break;
        case SHL: --sp; stack[sp - 1] = (i32)((u32)stack[sp - 1] << stack[sp]); break;
        case SHR: --sp; stack[sp - 1] >>= stack[sp]; break;
        case NEG: stack[sp - 1] = -stack[sp - 1]; break;
        case NOT: stack[sp - 1] = ~stack[sp - 1]; break;
        case DUP: stack[sp] = stack[sp - 1]; ++sp; break;
        case SWAP: { const i32 t = stack[sp - 1]; stack[sp - 1] = stack[sp - 2]; stack[sp - 2] = t; break; }
        case DROP: --sp; break;
        case LOAD: stack[sp++] = memory[code[pc++]]; break;
        case STORE: memory[code[pc++]] = stack[--sp]; break;
        case JUMP: pc = code[pc]; break;
        case JZERO: pc = stack[--sp] ? pc + 1 : code[pc]; break;
        case LESS: --sp; stack[sp - 1] = stack[sp - 1] < stack[sp]; break;
        case EQUAL: --sp; stack[sp - 1] = stack[sp - 1] == stack[sp]; break;
        case PRINT: put_number(stack[--sp]); put_char(' '); break;
        case CALL: frames[fp++] = pc + 1; pc = code[pc]; break;
        case RETURN: pc = frames[--fp]; break;
        default: return -steps;
        }
    }
    return 0;
}
static APART const char* kind_of(int c) {
    switch (c) {
    case ' ': case '\t': case '\n': return "space";
    case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8': case '9': return "digit";
    case '+': case '-': return "sign";
    case '*': case '/': case '%': return "product";
    case '(': case ')': case '[': case ']': case '{': case '}': return "bracket";
    case 'a': case 'e': case 'i': case 'o': case 'u': return "vowel";
    case '"': return "quote";
    default: return c >= 'b' && c <= 'z' ? "letter" : "other";
    }
}
static APART u32 mix(u32 h, const u8* p, u32 n) {                                 // what is left over goes through
    for (; n >= 4; n -= 4, p += 4) h = (h ^ (p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24)) * 0x5BD1E995;
    switch (n) {
    case 3: h ^= (u32)p[2] << 16; __attribute__((fallthrough));
    case 2: h ^= (u32)p[1] << 8; __attribute__((fallthrough));
    case 1: h = (h ^ p[0]) * 0x5BD1E995;
    }
    return h ^ h >> 15;
}
static APART i32 sparse(i32 v) {
    switch (v) {
    case -1000: return 1;
    case -1: return 2;
    case 0: return 3;
    case 17: return 4;
    case 256: return 5;
    case 65536: return 6;
    case 0x7FFFFFFF: return 7;
    default: return 0;
    }
}
static APART i32 calls_in_cases(i32 n, i32 v) {
    switch (n - 3) {
    case 0: return sparse(v) + 1;
    case 1: put_char('a'); return v;
    case 2: put_char('b'); return sparse(v + 1);
    case 3: return kind_of(v)[0];
    case 4: return (i32)mix((u32)v, (const u8*)"xyz", 3);
    case 6: put_number(v); return 0;
    }
    return -1;
}

void switches(void) {
    // The primes below 50, by trial; the factorial of 10, with a function; and one of each operation.
    static const short primes[] = {PUSH, 2, STORE, 0, LOAD, 0, PUSH, 50, LESS, JZERO, 55, PUSH, 2, STORE, 1, LOAD, 1, DUP, MUL, LOAD, 0, SWAP, LESS, JZERO, 30, LOAD, 0, PRINT, JUMP, 46,
                                   LOAD, 0, LOAD, 1, MOD, JZERO, 46, LOAD, 1, PUSH, 1, ADD, STORE, 1, JUMP, 15, LOAD, 0, PUSH, 1, ADD, STORE, 0, JUMP, 4, HALT};
    static const short factorial[] = {PUSH, 1, STORE, 0, PUSH, 10, DUP, JZERO, 13, CALL, 18, JUMP, 6, DROP, LOAD, 0, PRINT, HALT, DUP, LOAD, 0, MUL, STORE, 0, PUSH, 1, SUB, RETURN};
    put_number(interpret(primes, 100000)); put_char('\n');
    put_number(interpret(factorial, 1000)); put_char('\n');
    static const short sums[] = {PUSH, 100, PUSH, 7, DIV, PRINT, PUSH, 100, PUSH, 7, MOD, PRINT, PUSH, 12, PUSH, 10, XOR, PRINT, PUSH, 12, PUSH, 3, OR, PRINT, PUSH, -5, NEG, PRINT,
                                 PUSH, 5, PUSH, 20, SHL, PRINT, PUSH, -64, PUSH, 3, SHR, PRINT, PUSH, 4, PUSH, 4, EQUAL, PRINT, PUSH, 12, PUSH, 10, AND, NOT, PRINT, HALT};
    put_number(interpret(sums, 1000)); put_char('\n');
    const short bad[] = {77};
    put_number(interpret(bad, 10)); put_char('\n');
    for (int c = 0; c < 130; c += 1) { put_text(kind_of(c)); put_char(c % 13 == 12 ? '\n' : ' '); }
    for (u32 n = 0; n < 9; ++n) put_line("mix", mix(n, (const u8*)"abcdefgh", n));
    static const i32 keys[] = {-1000, -999, -1, 0, 1, 16, 17, 18, 255, 256, 65536, 0x7FFFFFFF, -2147483647};
    for (i32 n = 0; n < COUNT(keys); ++n) put_number(sparse(keys[n]));
    put_char('\n');
    for (i32 n = 0; n < 12; ++n) { put_number(calls_in_cases(n, 16)); put_char(' '); }
    put_char('\n');
}
