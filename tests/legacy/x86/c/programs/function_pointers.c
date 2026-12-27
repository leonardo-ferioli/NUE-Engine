// Functions that only data names: tables, objects with their methods, states that return the next state, callbacks with the conventions of Windows, and a function that
// is handed itself.
#include "programs.h"

#ifdef GUEST
#define STDCALL __attribute__((stdcall))
#define FASTCALL __attribute__((fastcall))
#define THISCALL __attribute__((thiscall))
#else
#define STDCALL
#define FASTCALL
#define THISCALL
#endif

typedef struct Shape Shape;
typedef struct { i32(THISCALL* area)(const Shape*); void(THISCALL* grow)(Shape*, i32); const char* name; } Methods;
struct Shape { const Methods* methods; i32 a, b; };

static i32 THISCALL square_area(const Shape* s) { return s->a * s->a; }
static void THISCALL square_grow(Shape* s, i32 by) { s->a += by; }
static i32 THISCALL rectangle_area(const Shape* s) { return s->a * s->b; }
static void THISCALL rectangle_grow(Shape* s, i32 by) { s->a += by; s->b -= by; }
static i32 THISCALL triangle_area(const Shape* s) { return s->a * s->b / 2; }
static const Methods square = {square_area, square_grow, "square"}, rectangle = {rectangle_area, rectangle_grow, "rectangle"}, triangle = {triangle_area, rectangle_grow, "triangle"};

typedef i32 STDCALL Fold(i32 value, i32 item, void* context);
static i32 STDCALL add_all(i32 value, i32 item, void* context) { ++*(i32*)context; return value + item; }
static i32 STDCALL largest(i32 value, i32 item, void* context) { *(i32*)context ^= item; return item > value ? item : value; }
static i32 STDCALL horner(i32 value, i32 item, void* context) { return value * *(const i32*)context + item; }
static APART i32 fold(Fold* f, const i32* items, i32 n, void* context) { i32 v = 0; while (n--) v = f(v, *items++, context); return v; }

typedef i32 FASTCALL Pair(i32 a, i32 b, i32 c);
static i32 FASTCALL first(i32 a, i32 b, i32 c) { return a - b + c; }
static i32 FASTCALL second(i32 a, i32 b, i32 c) { return (a ^ b) + c; }

typedef struct State { void* next; const char* s; i32 letters, digits; } State;
typedef void* Step(State*);
static void* in_space(State* s);
static void* in_word(State* s) { if (*s->s >= 'a' && *s->s <= 'z') { ++s->s; return in_word; } return in_space; }
static void* in_number(State* s) { if (*s->s >= '0' && *s->s <= '9') { ++s->s; return in_number; } return in_space; }
static void* in_space(State* s) {
    const char c = *s->s;
    if (!c) return 0;
    if (c >= 'a' && c <= 'z') { ++s->letters; return in_word; }
    if (c >= '0' && c <= '9') { ++s->digits; return in_number; }
    ++s->s;
    return in_space;
}

typedef i32 Itself(void* self, i32 n);
static i32 fibonacci(void* self, i32 n) { return n < 2 ? n : ((Itself*)self)(self, n - 1) + ((Itself*)self)(self, n - 2); }

void function_pointers(void) {
    Shape shapes[] = {{&square, 3, 0}, {&rectangle, 4, 9}, {&triangle, 10, 7}, {&square, -5, 1}};
    for (int round = 0; round < 3; ++round)
        for (i32 n = 0; n < COUNT(shapes); ++n) {
            shapes[n].methods->grow(&shapes[n], round);
            put_text(shapes[n].methods->name); put_char(' ');
            put_number(shapes[n].methods->area(&shapes[n])); put_char('\n');
        }
    static const i32 items[] = {5, -3, 12, 7, 0, 99, -40};
    static Fold* const folds[] = {add_all, largest, horner};
    for (i32 n = 0; n < COUNT(folds); ++n) { i32 context = 3; put_number(fold(folds[n], items, COUNT(items), &context)); put_char(' '); put_number(context); put_char('\n'); }
    static Pair* const pairs[] = {first, second, first};
    for (i32 n = 0; n < COUNT(pairs); ++n) { put_number(pairs[n](n + 10, 3, 100 * n)); put_char('\n'); }
    State state = {0, "abc 123 x9 77 zz", 0, 0};
    i32 steps = 0;
    for (void* step = in_space; step; step = ((Step*)step)(&state)) ++steps;
    put_number(state.letters); put_char(' '); put_number(state.digits); put_char(' '); put_number(steps); put_char('\n');
    put_number(fibonacci(fibonacci, 15)); put_char('\n');
}
