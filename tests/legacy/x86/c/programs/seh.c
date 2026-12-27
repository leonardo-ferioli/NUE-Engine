// How the frames that the compiler lays out for __try are used, written for this test from what is publicly known of the interface: the chain at fs:[0], the handler that
// each frame names, and the scope table, whose filters and __finally blocks run in the frame of the function they belong to.
#include "seh.h"

#define FS __attribute__((address_space(257)))
#define END ((Frame*)-1)

typedef struct { int outer; void* filter; void* block; } Scope;      // filter 0: a __finally block
typedef struct Frame Frame;
typedef int Handler(Record*, Frame*, void* context, void* dispatcher);
struct Frame { Frame* next; Handler* handler; const Scope* scopes; int level; };       // the frame pointer of the function is 16 bytes above, or as the function itself makes it
typedef struct { Record* record; void* context; } Pointers;

enum { UNWINDING = 2, GO_ON = 0, SEARCH = 1 };

static Frame* chain(void) { return *(Frame* FS*)0; }
static void set_chain(Frame* f) { *(Frame* FS*)0 = f; }

static __attribute__((noinline)) int call_in_frame(void* function, void* frame) {
    int result;
    __asm__ __volatile__("pushl %%ebp\n movl %%ecx, %%ebp\n calll *%%eax\n popl %%ebp" : "=a"(result), "+c"(frame) : "0"(function) : "edx", "ebx", "esi", "edi", "memory", "cc");
    return result;
}
static __attribute__((noinline, noreturn)) void jump_in_frame(void* place, void* frame) {
    __asm__ __volatile__("movl %%ecx, %%ebp\n jmpl *%%eax" : : "a"(place), "c"(frame));
    __builtin_unreachable();
}

static void leave_levels(Frame* f, int level) {
    while (f->level != level && f->level != -1) {
        const Scope* const s = &f->scopes[f->level];
        f->level = s->outer;
        if (!s->filter) call_in_frame(s->block, (char*)f + 16);
    }
}
// Every frame inside the target is told to clean up, and goes.
static void unwind(Frame* target, Record* record) {
    record->flags |= UNWINDING;
    for (Frame* f = chain(); f != target && f != END; f = chain()) {
        f->handler(record, f, 0, 0);
        set_chain(f->next);
    }
}

int _except_handler3(Record* record, Frame* f, void* context, void* dispatcher) {
    (void)dispatcher;
    if (record->flags & UNWINDING) { leave_levels(f, -1); return SEARCH; }
    Pointers pointers = {record, context};
    ((Pointers**)f)[-1] = &pointers;                                               // where __exception_code() looks
    for (int level = f->level; level != -1; level = f->scopes[level].outer) {
        const Scope* const s = &f->scopes[level];
        if (!s->filter) continue;
        const int answer = call_in_frame(s->filter, (char*)f + 16);
        if (answer < 0) return GO_ON;
        if (!answer) continue;
        unwind(f, record);
        leave_levels(f, level);
        f->level = s->outer;
        jump_in_frame(s->block, (char*)f + 16);
    }
    return SEARCH;
}

void raise_exception(unsigned code) {
    Record record = {code, 0, 0, __builtin_return_address(0), 0, {0}};
    for (Frame* f = chain(); f != END; f = f->next) if (f->handler(&record, f, 0, 0) == GO_ON) return;
    __builtin_trap();                                                               // nobody took it
}
