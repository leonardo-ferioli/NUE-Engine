// __try, __except and __finally as this compiler writes them, for the guest alone: other hosts have none. What it has to print is in run.cpp.
#include "programs.h"
#include "seh.h"

static APART int accepts(unsigned code, unsigned wanted) { put_char('f'); return code == wanted ? 1 : 0; }

static APART int guarded(unsigned code) {                                          // the filter takes 7 and nothing else
    int r = 0;
    __try {
        r = 1;
        if (code) raise_exception(code);
        r = 2;
    } __except (accepts(__exception_code(), 7)) { r += 10; }
    return r;
}
static APART int nested(unsigned code) {
    int r = 0;
    __try {
        __try {
            __try { r = guarded(code); } __finally { put_char('1'); r += 100; }
        } __finally { put_char('2'); r += 1000; }
        put_char('n');
    } __except (accepts(__exception_code(), 8)) { put_char('x'); r += 10000; }
    return r;
}
static APART int depth(int n) {                                                    // one frame for each level, and one of them takes it
    __try {
        if (!n) raise_exception(20);
        return depth(n - 1);
    } __except (n == 5 ? 1 : 0) { return n * 100; }
}
static APART int quotient(int a, int b) {
    __try { return divide(a, b); } __except (__exception_code() == 0xC0000094u ? 1 : 0) { return -1; }
}
static APART int again(void) {                                                      // the block goes back into the __try
    volatile int left = 1000;
    int rounds = 0;
    while (left) {
        __try { --left; raise_exception(30); } __except (1) { ++rounds; }
    }
    return rounds;
}
static APART int leaves(int a) {
    int r = 0;
    __try {
        if (a) __leave;
        r = 5;
        touch();
    } __finally { r += 50; }
    return r;
}

void exceptions(void) {
    put_number(guarded(0)); put_char('\n');
    put_number(guarded(7)); put_char('\n');
    put_number(nested(0)); put_char('\n');
    put_number(nested(7)); put_char('\n');
    put_number(nested(8)); put_char('\n');
    put_number(depth(12)); put_char('\n');
    put_number(quotient(77, 7)); put_char(' '); put_number(quotient(77, 0)); put_char('\n');
    put_number(again()); put_char('\n');
    put_number(leaves(0)); put_char(' '); put_number(leaves(1)); put_char('\n');
    put_number(guarded(7)); put_char('\n');                                         // and the chain of frames is as it was
}
