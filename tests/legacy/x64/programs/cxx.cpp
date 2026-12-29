// Exceptions of C++: what is thrown, who takes it, which destructors run and in what order, and that the function that goes on has its registers and its frame
// as they were. The compiler's tables and the library that reads them are different things on the two consoles; what a program sees is not. No header: what the
// compiler asks for is in support.c on Windows, in unwinder.cpp and cxx_runtime.cpp on PlayStation 4, and in the C++ library where this is compiled for this
// machine.
#include "guest.h"

#if defined(_WIN32) || !defined(GUEST)
#define THROUGH_HOST 1                                 // a function of the host between the throw and the catch: PlayStation 4's own unwinder does not know it
extern "C" IMPORT void call_host(void (*function)(u64), u64 argument);
#endif

namespace {

u64 g_trace;                                           // of everything that happens, in its order
int g_guards, g_problems, g_copies;
NOINLINE void mark(u64 v) { g_trace = (g_trace ^ v) * 0x100000001B3ull + (g_trace >> 31); }
void report(const char* name) {
    put(name, g_trace);
    put("  guards left", static_cast<u64>(g_guards));
    put("  problems left", static_cast<u64>(g_problems));
    put("  copies", static_cast<u64>(g_copies));
}

struct Guard {
    explicit Guard(u64 n) : n(n) { ++g_guards; mark(n); }
    ~Guard() { --g_guards; mark(n | 0x8000); }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
    u64 n;
};
struct Problem {
    explicit Problem(int code) : code(code) { ++g_problems; }
    Problem(const Problem& o) : code(o.code) { ++g_problems; ++g_copies; }
    ~Problem() { --g_problems; mark(0x9000 + static_cast<u64>(code)); }
    int code;
};
struct Worse : Problem {
    Worse(int code, s64 more) : Problem(code), more(more) {}
    s64 more;
};
struct Left { int a; };
struct Right { int b; };
struct Both : Left, Right { int c; };                  // a catch of Right& gets an address inside the object
struct Far : virtual Left { int d; };                  // and here one that the object itself has to say
struct Plain { double v[3]; };
const Problem* g_pointed;

// ---- across three frames, and who takes it
NOINLINE double inner(int kind, double keep) {
    Guard here(100);
    switch (kind) {
    case 1: throw 42;
    case 2: throw Problem(7);
    case 3: throw Worse(8, -9);
    case 4: throw "some text";
    case 5: { Both both; both.a = 1; both.b = 2; both.c = 3; throw both; }
    case 6: throw keep;
    case 7: throw static_cast<const Worse*>(g_pointed);
    case 8: { Far far; far.a = 5; far.d = 6; throw far; }
    case 9: throw static_cast<u64>(1) << 40;
    case 10: throw Plain{{keep, 2, 3}};
    default: return keep * 0.5;
    }
}
NOINLINE double middle(int kind, double keep) {
    Guard first(20), second(21);
    u64 room[6];
    for (int i = 0; i < 6; ++i) room[i] = static_cast<u64>(i * kind);
    const double v = inner(kind, keep * 2);
    mark(room[kind % 6]);
    return v + static_cast<double>(first.n);
}
NOINLINE double outer(int kind, double keep) {
    Guard here(30);
    double v = 0;
    try { v = middle(kind, keep + 1); }
    catch (const double& taken) { mark(static_cast<u64>(taken * 8)); v = -taken; }                        // the others go through
    mark(31);
    return v;
}
NOINLINE u64 catcher(int kind) {
    double kept = kind * 1.5, sum = 0.25;              // in registers that a call keeps, where the convention has any
    u64 a = static_cast<u64>(kind) * 3, b = a + 1, c = a ^ 0x55, result = 0;
    for (int round = 0; round < 3; ++round) {
        try { sum += outer(kind, kept); result += 1; }
        catch (int v) { result += 100 + static_cast<u64>(v); }
        catch (const Worse& w) { result += 200 + static_cast<u64>(w.code) + static_cast<u64>(w.more); }
        catch (Problem p) { result += 300 + static_cast<u64>(p.code); p.code = 99; }
        catch (const char* text) { result += 400 + strlen(text); }
        catch (Right& r) { result += 500 + static_cast<u64>(r.b); }
        catch (const Problem* p) { result += 600 + static_cast<u64>(p->code); }
        catch (Left& l) { result += 700 + static_cast<u64>(l.a); }
        catch (const Plain& p) { result += 800 + static_cast<u64>(p.v[0]) + static_cast<u64>(p.v[2]); }
        catch (...) { result += 900; }
        result = result * 31 + (a ^ b << 8 ^ c << 16);
        a += static_cast<u64>(round); b *= 3; c -= b; kept += 0.5; sum *= 1.5;
    }
    return result ^ static_cast<u64>(static_cast<s64>((sum + kept) * 1024));
}
void across_frames() {
    const Worse pointed(55, 1);
    g_pointed = &pointed;
    for (int kind = 0; kind <= 10; ++kind) mark(catcher(kind));
}

// ---- thrown again, thrown in place of another, thrown inside a catch block
NOINLINE void again(int depth) {
    Guard here(static_cast<u64>(40 + depth));
    try {
        if (depth == 0) throw Problem(5);
        again(depth - 1);
    } catch (Problem& p) { p.code += depth; throw; }
}
NOINLINE int replace(int n) {
    try {
        try { Guard here(50); throw Problem(n); }
        catch (const Problem& p) { Guard here(51); mark(static_cast<u64>(p.code)); throw Worse(p.code * 2, 3); }
    } catch (const Worse& w) {
        try { Guard here(52); throw w.code; }
        catch (int v) { mark(static_cast<u64>(v)); return v + static_cast<int>(w.more); }                 // out of two catch blocks at once
    }
    return -1;
}
NOINLINE int late(int n) {                             // the first is still there after a second one came and went
    int sum = 0;
    for (int i = 0; i < n; ++i) {
        try {
            try { throw Problem(i); }
            catch (...) {
                try { throw Worse(i, i); } catch (const Problem& p) { sum += p.code; }
                throw;
            }
        } catch (const Problem& p) {
            if (p.code == 3) continue;
            if (p.code == 6) break;
            sum += p.code * 100;
        }
    }
    return sum;
}
void rethrown() {
    try { again(12); } catch (const Problem& p) { mark(static_cast<u64>(p.code)); }
    mark(static_cast<u64>(replace(8)));
    mark(static_cast<u64>(late(9)));
}

// ---- objects that are only half made
struct Part {
    Part(u64 n, bool bad) : guard(n) { if (bad) throw static_cast<int>(n); }
    Guard guard;
};
struct Whole {
    explicit Whole(int bad) : a(60, bad == 0), b(61, bad == 1), c(62, bad == 2) { if (bad == 3) throw 63; }
    Part a, b, c;
};
int g_made;
struct Element {
    Element() : guard(static_cast<u64>(70 + g_made)) { if (++g_made == 4) throw Problem(70); }
    Guard guard;
};
struct Tried {
    Tried() try : guard(80) { throw 81; } catch (int v) { mark(static_cast<u64>(v)); }                    // which throws it again by itself
    Guard guard;
};
struct Quiet { ~Quiet() { try { Guard here(82); throw 9; } catch (int v) { mark(static_cast<u64>(v)); } } };
void half_made() {
    for (int bad = 0; bad <= 4; ++bad) {
        try { Whole whole(bad); mark(64); }
        catch (int v) { mark(static_cast<u64>(v)); }
    }
    g_made = 0;
    try { Element list[6]; mark(static_cast<u64>(sizeof list)); }
    catch (const Problem& p) { mark(static_cast<u64>(p.code)); }
    try { Tried tried; } catch (int v) { mark(static_cast<u64>(v + 1)); }
    try { Quiet quiet; Guard here(83); throw Problem(84); }                                               // an exception while another is on its way
    catch (const Problem& p) { mark(static_cast<u64>(p.code)); }
}

// ---- frames of every kind
NOINLINE u64 sized(int n) {                            // whose size only the run knows
    u8* const room = static_cast<u8*>(__builtin_alloca(static_cast<usize>(n) * 24 + 8));
    for (int i = 0; i < n * 24; ++i) room[i] = static_cast<u8>(i * n);
    Guard here(90);
    u64 sum = 0;
    try {
        if (n > 2) throw n;
        sum = 5;
    } catch (int v) { for (int i = 0; i < v * 24; ++i) sum = sum * 3 + room[i]; }
    return sum + room[n];
}
NOINLINE u64 large(int n) {                            // several pages
    volatile u8 room[12000];
    for (u32 i = 0; i < sizeof room; i += 1000) room[i] = static_cast<u8>(i / 1000 + static_cast<u32>(n));
    try { if (n) large(n - 1); else throw 3; }
    catch (int v) { room[1000] = static_cast<u8>(room[1000] + v); if (n < 3) throw; }
    return room[1000] * 256ull + room[11000];
}
NOINLINE void deep(int n) {
    Guard here(static_cast<u64>(n));
    if (n == 0) throw static_cast<u64>(77);
    deep(n - 1);
    mark(1);
}
NOINLINE double maybe(int i, double v) { if (i % 3 == 0) throw i; return v * 1.0625; }
NOINLINE double steady(int n) {                        // sums that live across calls which throw
    double total = 1, other = 0.5, third = 3;
    for (int i = 0; i < n; ++i) {
        try { total += maybe(i, other); other += 0.125; }
        catch (int v) { total -= v * 0.5; third += total * 0.25; }
    }
    return total + other * 1000 + third;
}
void frames() {
    for (int n = 1; n < 9; ++n) mark(sized(n));
    mark(large(5));
    try { deep(60); } catch (u64 v) { mark(v); }
    mark(static_cast<u64>(static_cast<s64>(steady(40) * 65536)));
    void (*const pointer)(int) = deep;
    try { pointer(3); } catch (...) { mark(2); }
}

#if defined(THROUGH_HOST)
void called_back(u64 n) {
    Guard here(n);
    if (n == 6) throw Problem(6);
    call_host(called_back, n + 1);
    mark(3);
}
#endif

}  // namespace

extern "C" EXPORT void cxx_main(u64 seed) {
    g_trace = seed;
    g_copies = 0;                                      // it may run more than once
    across_frames();
    report("across frames");
    rethrown();
    report("rethrown");
    half_made();
    report("half made");
    frames();
    report("frames");
}
#if defined(THROUGH_HOST)
extern "C" EXPORT void cxx_host_main(u64 seed) {
    g_trace = seed;
    g_copies = 0;
    try { called_back(1); } catch (const Problem& p) { mark(static_cast<u64>(p.code)); }
    report("through the host");
}
#endif
