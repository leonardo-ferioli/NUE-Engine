// What C++ makes of classes: tables of virtual functions, functions that correct `this` first, bases that are there once, pointers to members, objects that are made before
// the program begins.
#include "subject.hpp"

namespace {

struct Arena {                                                                          // where the objects live. Nothing is given back
    alignas(16) uint8_t bytes[4096];
    size_t used = 0;
    uint32_t deleted = 0;
};
Arena g_arena;
struct Placed {
    static void* operator new(size_t size) { void* const p = g_arena.bytes + g_arena.used; g_arena.used += (size + 15) & ~size_t(15); return p; }
    static void operator delete(void*) { ++g_arena.deleted; }
};

// ---- one base
struct Shape : Placed {
    explicit Shape(int32_t id) : id(id) {}
    virtual ~Shape() { say("no shape %d\n", id); }
    virtual int32_t area() const = 0;
    virtual const char* name() const { return "shape"; }
    virtual Shape* larger(int32_t by) { id += by; return this; }
    int32_t id;
};
struct Square : Shape {
    Square(int32_t id, int32_t a) : Shape(id), a(a) {}
    ~Square() override { say("no square %d\n", a); }
    int32_t area() const override { return a * a; }
    const char* name() const override { return "square"; }
    Square* larger(int32_t by) override { a += by; return this; }
    int32_t a;
};
struct Box final : Square {
    Box(int32_t id, int32_t a, int32_t b) : Square(id, a), b(b) {}
    int32_t area() const override { return 2 * Square::area() + 4 * a * b; }
    const char* name() const override { return "box"; }
    int32_t b;
};
NOINLINE int32_t total(Shape* const* shapes, uint32_t count) {
    int32_t sum = 0;
    for (uint32_t n = 0; n < count; ++n) sum += shapes[n]->area() * (shapes[n]->name()[0] == 'b' ? 3 : 1);
    return sum;
}

// ---- several bases: calls through the second one go by a function that moves `this`
struct Reader { virtual uint32_t read() = 0; virtual uint32_t kind() const { return 1; } uint32_t position = 5; };
struct Writer { virtual void write(uint32_t v) = 0; virtual uint32_t kind() const { return 2; } virtual Writer* self() { return this; } uint32_t written = 0; };
struct File : Reader, Writer {
    uint32_t read() override { return data[position++ & 7]; }
    void write(uint32_t v) override { data[(position + written++) & 7] = v; }
    uint32_t kind() const override { return 3; }
    File* self() override { return this; }                                              // the caller gets a Writer*: the result is moved back
    uint32_t data[8] = {10, 20, 30, 40, 50, 60, 70, 80};
};
NOINLINE uint32_t copy(Reader& from, Writer& to, uint32_t count) {
    uint32_t sum = 0;
    while (count--) { const uint32_t v = from.read(); to.write(v + 1); sum = sum * 7 + v; }
    return sum + from.kind() * 100 + to.kind() * 1000 + uint32_t(to.self() == &to) * 10000;
}

// ---- a base that is there once, however many ways lead to it: where it is, the table knows
struct Node { explicit Node(uint32_t v) : v(v) {} virtual uint32_t value() const { return v; } virtual ~Node() { say("no node %u\n", v); } uint32_t v; };
struct Left : virtual Node { explicit Left(uint32_t v) : Node(v), left(v + 1) {} uint32_t value() const override { return v + left; } uint32_t left; };
struct Right : virtual Node { explicit Right(uint32_t v) : Node(v), right(v + 2) {} virtual uint32_t twice() const { return 2 * value(); } uint32_t right; };
struct Both : Left, Right { explicit Both(uint32_t v) : Node(v), Left(v * 10), Right(v * 100) {} uint32_t value() const override { return v + left * 3 + right * 5; } };
NOINLINE uint32_t ask(const Node& n, const Right* r) { return n.value() * 10 + (r ? r->twice() + r->v : 0); }

// ---- pointers to members
struct Machine {
    uint32_t a = 3, b = 4;
    uint32_t add(uint32_t v) { return a += v; }
    uint32_t times(uint32_t v) { return b *= v; }
    virtual uint32_t both(uint32_t v) { return a * b + v; }
    virtual ~Machine() = default;
    static void operator delete(void*) {}
};
struct Better : Machine { uint32_t both(uint32_t v) override { return a + b + v; } };
using Step = uint32_t (Machine::*)(uint32_t);
NOINLINE uint32_t run(Machine& m, const Step* steps, uint32_t count, uint32_t Machine::*field) {
    uint32_t r = 0;
    for (uint32_t n = 0; n < count; ++n) if (steps[n]) r = r * 31 + (m.*steps[n])(n + 2);
    return r + m.*field;
}

// ---- before the program begins, in the order in which they stand here
uint32_t g_order = 1;
struct Early {
    explicit Early(uint32_t v) : value(v), place(g_order++) {}
    ~Early() { value = 0; }
    uint32_t value, place;
};
Early g_first(hidden(11u)), g_second(g_first.value * 2);
[[clang::no_destroy]] const Square g_square(77, hidden(6));                              // its destructor would speak when nobody listens any more
uint32_t (*const g_functions[])(uint32_t) = {[](uint32_t v) { return v + 1; }, [](uint32_t v) { return v * v; }, [](uint32_t v) { return ~v; }};

// ---- objects inside functions: made by the first call
NOINLINE Early& inside(uint32_t v) {
    static Early e(v + 1000);
    return e;
}

// ---- functions with something of their own
template <class F> NOINLINE uint32_t with(F f, uint32_t count) { uint32_t r = 0; for (uint32_t n = 0; n < count; ++n) r ^= f(n) << (n & 7); return r; }
struct Function {                                                                       // like std::function, small
    template <class F> Function(const F& f) {
        static_assert(sizeof f <= sizeof room);
        __builtin_memcpy(room, &f, sizeof f);
        call = [](const void* p, uint32_t v) { return (*static_cast<const F*>(p))(v); };
    }
    uint32_t operator()(uint32_t v) const { return call(room, v); }
    uint32_t (*call)(const void*, uint32_t);
    alignas(8) uint8_t room[24] = {};
};

}  // namespace

SUBJECT(classes) {
    say("%u %u %u %u, %d %s\n", g_first.value, g_second.value, g_first.place, g_second.place, g_square.area(), g_square.name());
    Shape* shapes[] = {new Square(1, 5), new Box(2, 3, 4), new Square(3, 7)};
    say("%d", total(shapes, 3));
    for (Shape* s : shapes) say(" %s %d", s->larger(2)->name(), s->area());
    say("\n");
    for (Shape* s : shapes) delete s;
    say("%u deleted\n", g_arena.deleted);

    File a, b;
    b.position = 2;
    const uint32_t first = copy(a, b, 5), second = copy(b, a, 11);
    say("%u %u %u %u\n", first, second, a.written, b.position);
    {
        Both both(3);
        const Left left(5);
        const Right right(6);
        say("%u %u %u\n", ask(both, &both), ask(left, nullptr), ask(right, &right));
    }
    Machine m;
    Better better;
    const Step steps[] = {&Machine::add, &Machine::both, nullptr, &Machine::times, &Machine::both};
    say("%u %u\n", run(m, steps, 5, &Machine::a), run(better, steps, 5, &Machine::b));
    const uint32_t one = inside(1).value++, two = inside(2).value;
    say("%u %u\n", one, two);
    uint32_t f = 5;
    for (uint32_t n = 0; n < 9; ++n) f = g_functions[n % 3](f);
    const uint32_t k = hidden(3u);
    const Function kept = [k, f](uint32_t v) { return v * k + f; };
    say("%u %u %u\n", f, with([&](uint32_t n) { return n * k ^ f; }, 20), with(kept, 20));
}
