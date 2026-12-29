// Exceptions of C++, and the questions about types that go with them. The guest brings everything with it, as the module of a game does: LLVM's unwinder reads the tables, walks
// over the frames of the guest's stack, sets the registers of the handler's frame and jumps into the middle of its function.
#include "subject.hpp"

namespace {

struct Trace {                                                                          // says when it goes
    explicit Trace(int32_t id) : id(id) {}
    ~Trace() { say("~%d ", id); }
    int32_t id;
};
uint32_t g_copies, g_gone;                                                              // several threads count
void count(uint32_t& what) { __atomic_fetch_add(&what, 1, __ATOMIC_RELAXED); }
struct Error {
    explicit Error(int32_t code) : code(code) {}
    Error(const Error& o) : code(o.code) { count(g_copies); }
    virtual ~Error() { count(g_gone); }
    virtual const char* what() const { return "error"; }
    int32_t code;
};
struct Range : Error { explicit Range(int32_t code) : Error(code) {} const char* what() const override { return "range"; } };
struct Other { virtual ~Other() = default; virtual int32_t other() const { return value; } int32_t value = 31; };
struct Both : Other, Range { explicit Both(int32_t code) : Range(code) {} const char* what() const override { return "both"; } };          // its Error is not where it begins
struct Left : virtual Error { Left() : Error(1) {} int32_t left = 2; };
struct Right : virtual Error { Right() : Error(3) {} int32_t right = 4; };
struct Diamond : Left, Right { explicit Diamond(int32_t code) : Error(code) {} const char* what() const override { return "diamond"; } };
struct Secret : private Error { explicit Secret(int32_t code) : Error(code) {} int32_t tell() const { return code; } };          // nobody may know that it is an Error
struct Large { uint64_t v[20]; };

Both g_both(77);

NOINLINE uint32_t thrower(uint32_t kind) {
    switch (kind) {
        case 0: throw 5;
        case 1: throw uint64_t(1) << 40;
        case 2: throw "a text";
        case 3: throw 2.5;
        case 4: throw Error(4);
        case 5: throw Range(5);
        case 6: throw Both(6);
        case 7: throw Diamond(7);
        case 8: throw Secret(8);
        case 9: throw &g_both;
        case 10: { Large l = {}; l.v[19] = 19; throw l; }
        case 11: throw uint8_t(200);
        case 12: throw static_cast<const Other*>(&g_both);
        default: return kind * 3;
    }
}
NOINLINE uint32_t catcher(uint32_t kind) {
    const Trace here(int32_t(kind));
    try {
        const Trace inside(100 + int32_t(kind));
        return thrower(kind);
    } catch (int32_t v) { say("int %d ", v);
    } catch (uint64_t v) { say("long %lx ", v);
    } catch (const char* s) { say("%s ", s);
    } catch (double v) { say("double %f ", v);
    } catch (const Range& e) { say("%s %d as range ", e.what(), e.code);
    } catch (const Error& e) { say("%s %d as error ", e.what(), e.code);
    } catch (Range* e) { say("pointer to %s %d ", e->what(), e->code);
    } catch (const Other* o) { say("pointer to other %d ", o->other());
    } catch (const Large& l) { say("large %lu ", l.v[19]);
    } catch (...) { say("anything ");
    }
    return kind;
}

// What a function keeps in the registers that calls leave alone has to be there in the handler, however deep the throw was.
NOINLINE uint32_t dive(uint32_t depth, uint32_t seed, double real) {
    const uint32_t a = seed * 7, b = seed ^ 0x5555, c = seed + depth;
    const double x = real * 0.5, y = real * 0.25 - depth;
    if (!depth) {
        if (seed & 1) return seed;
        throw Error(int32_t(seed));
    }
    const uint32_t r = dive(depth - 1, a ^ c, x + y);
    return r + a + b * 3 + c * 5 + uint32_t(int32_t(x + y));
}
NOINLINE void registers(uint32_t seed) {
    const uint32_t a = seed + 1, b = seed * 3, c = seed ^ 77, d = seed << 3, e = seed >> 1;
    const double p = seed * 0.5, q = seed * 0.25, r = seed + 0.125;
    uint32_t caught = 0;
    for (uint32_t n = 0; n < 6; ++n) {
        try { caught += dive(n * 5, a + n * 3, p); } catch (const Error& error) { caught = caught * 31 + uint32_t(error.code) + a; }
    }
    say("%x %u %u %u %u %u %f\n", caught, a, b, c, d, e, p * 3 + q * 5 + r);
}

// ---- thrown again, thrown out of a handler, and thrown while another one is on its way
NOINLINE int32_t again(int32_t v) {
    try {
        try { throw Range(v); } catch (Error& e) {
            e.code += 100;
            const Trace t(1);
            if (v & 1) throw;
            throw Error(e.code * 2);
        }
    } catch (Range e) { return e.code; } catch (const Error& e) { return -e.code; }     // the first one is a copy
}
struct Careful {                                                                        // its destructor throws and catches while the stack is being unwound
    ~Careful() {
        try { const Trace t(2); throw 9; } catch (int32_t v) { say("careful %d ", v); }
        say("gone ");
    }
};
NOINLINE void nested() {
    try {
        const Careful c;
        try { throw Error(50); } catch (const Error& outer) {
            try { throw Range(51); } catch (const Error& inner) { say("%s in %s ", inner.what(), outer.what()); }
            say("and %d again ", outer.code);
            throw;
        }
    } catch (const Error& e) { say("out: %d\n", e.code); }
}
// ---- objects that are only half made
struct Part { Part(int32_t id, bool fails) : id(id) { if (fails) throw id; say("+%d ", id); } ~Part() { say("-%d ", id); } int32_t id; };
struct Whole { explicit Whole(int32_t at) : a(1, at == 1), b(2, at == 2), c{Part(3, at == 3), Part(4, at == 4)}, d(5, at == 5) {} Part a, b, c[2], d; };
NOINLINE void made(int32_t at) {
    try { const Whole w(at); say("whole "); } catch (int32_t v) { say("not %d", v); }
    say("\n");
}
// ---- a frame whose size is known only then, with a function between that knows nothing of exceptions
extern "C" NOINLINE void pass_on(void (*f)(uint32_t), uint32_t v) { f(v); say("not here "); }
NOINLINE uint32_t with_room(uint32_t count) {
    uint32_t* const v = static_cast<uint32_t*>(__builtin_alloca(count * 4));
    for (uint32_t n = 0; n < count; ++n) v[n] = n * n;
    try { pass_on([](uint32_t k) { thrower(k % 6); }, count);
    } catch (int32_t e) { v[1] = uint32_t(e);
    } catch (const Error& e) { v[2] = uint32_t(e.code) * 100;
    } catch (...) { v[3] = 1000; }
    uint32_t sum = 0;
    for (uint32_t n = 0; n < count; ++n) sum = sum * 3 + v[n];
    return sum;
}

void work(void* user, uint32_t number) {                                                // each thread has its own
    uint64_t sum = 0;
    for (uint32_t n = 0; n < 300; ++n) {
        try { sum += dive(n % 9, number * 1000 + n, n); } catch (const Error& e) { sum = sum * 31 + uint32_t(e.code); }
        try { try { throw uint64_t(n); } catch (uint64_t v) { sum += v; throw number; } } catch (uint32_t v) { sum ^= v; }
    }
    static_cast<uint64_t*>(user)[number] = sum;
}

NOINLINE int32_t kind_of(Error* e) {
    int32_t r = 0;
    if (dynamic_cast<Range*>(e)) r |= 1;
    if (Both* const b = dynamic_cast<Both*>(e)) r |= 2 | (b->code == e->code ? 4 : 0);
    if (Other* const o = dynamic_cast<Other*>(e)) r |= 8 | (o->other() == 31 ? 16 : 0); // across: Error knows nothing of Other
    if (Diamond* const d = dynamic_cast<Diamond*>(e)) r |= 32 | (d->right == 4 ? 64 : 0);
    if (Right* const s = dynamic_cast<Right*>(e)) r |= 128 | (s->right == 4 ? 256 : 0);
    if (dynamic_cast<void*>(e) != static_cast<void*>(e)) r |= 512;                      // the whole begins somewhere else
    return r;
}

}  // namespace

SUBJECT(exceptions) {
    for (uint32_t kind = 0; kind < 14; ++kind) { const uint32_t v = catcher(kind); say("= %u\n", v); }
    registers(12345);
    const int32_t one = again(3), two = again(4);
    say("%d %d\n", one, two);
    nested();
    for (int32_t at = 0; at < 6; ++at) made(at);
    for (uint32_t n = 6; n < 12; ++n) { const uint32_t sum = with_room(n); say("%x ", sum); }
    uint64_t sums[4];
    run_threads(&work, sums, 4);
    say("\n%lx %lx %lx %lx\n", sums[0], sums[1], sums[2], sums[3]);
    Error error(1);
    Range range(2);
    Both both(3);
    Diamond diamond(4);
    for (Error* const e : {&error, static_cast<Error*>(&range), static_cast<Error*>(&both), static_cast<Error*>(&diamond)}) { const int32_t kinds = kind_of(e); say("%x ", kinds); }
    say("\n%u copies\n", g_copies);
    say("%u gone\n", g_gone);
}
