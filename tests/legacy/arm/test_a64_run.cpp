// The run time of 64-bit code, by functions that are written by hand: the table of functions, what a host may put into it and call things, starts and ends of threads,
// what stops and with which words.
#include "a64/landing/hand.hpp"

#include <memory>

using namespace hand;

template <uint32_t n> static void f(A64Context& c) { c.x[0] = n; }

TEST_CASE(modules_and_host_functions) {
    static const A64Entry one[] = {{0x0, &f<1>}, {0x10, &f<2>}, {0x7C, &f<3>}, {0x80, &f<4>}, {0xFFC, &f<5>}}, two[] = {{0x24, &f<6>}};
    static const A64ResumePoint in_two[] = {{0x28, 0x24}, {0x40, 0x24}};
    static uint64_t image;
    static A64Module first = module_of("first", one, 0x1000), second = module_of("second", two, in_two, 0x64);
    first.image = &image;
    A64Code code;
    uint64_t offset = 0;
    CHECK(code.find(0x10000) == nullptr && code.module_at(0x10000) == nullptr && code.find(0) == nullptr);
    code.attach(first, 0x10000);
    code.attach(second, 0x11000);                                           // directly behind it
    CHECK_EQ(image, 0x10000u);
    CHECK(code.find(0x10000) == &f<1> && code.find(0x10010) == &f<2> && code.find(0x1007C) == &f<3> && code.find(0x10080) == &f<4> && code.find(0x10FFC) == &f<5> && code.find(0x11024) == &f<6>);
    for (const uint64_t none : {0x10004, 0x10011, 0x10012, 0x10078, 0x10084, 0x10FF8, 0x11000, 0x11028, 0x11064, 0xFFFC, 0x210000}) CHECK(code.find(none) == nullptr);
    CHECK(code.resume_point(0x11028) && code.resume_point(0x11040) && !code.resume_point(0x11024) && !code.resume_point(0x1102C) && !code.resume_point(0x10010) && !code.resume_point(0x9000));
    CHECK(code.module_at(0x10FFF, &offset) == &first && offset == 0xFFF && code.module_at(0x11063, &offset) == &second && offset == 0x63 && code.module_at(0x11064) == nullptr);

    code.set(0x7F0000000010, &f<9>);
    code.set(0x10010, &f<8>);                                               // in place of a function of the guest, and where none begins
    code.set(0x10014, &f<7>);
    CHECK(code.find(0x7F0000000010) == &f<9> && code.find(0x10010) == &f<8> && code.find(0x10014) == &f<7> && code.find(0x10000) == &f<1>);
    code.attach(first, 0x40000);                                            // it moves, and what the host said about the old place stays there
    CHECK_EQ(image, 0x40000u);
    CHECK(code.find(0x10000) == nullptr && code.find(0x10010) == &f<8> && code.find(0x40010) == &f<2> && code.find(0x11024) == &f<6>);
    code.attach(first, 0x10000);
    CHECK(code.find(0x10010) == &f<8> && code.find(0x40010) == nullptr);
    code.set(0x10010, nullptr);
    code.set(0x10018, nullptr);
    CHECK(code.find(0x10010) == &f<2> && code.find(0x10014) == &f<7>);
    code.set(0x10014, nullptr);
    CHECK(code.find(0x10010) == &f<2> && code.find(0x10014) == nullptr);
    code.detach(first);
    code.detach(first);
    CHECK(code.find(0x10000) == nullptr && code.find(0x11024) == &f<6>);
    code.detach(second);
    CHECK(code.find(0x11024) == nullptr && code.find(0x7F0000000010) == &f<9>);

    A64Code another;                                                        // a second process: the tables have nothing in common
    another.attach(second, 0x10000);
    CHECK(another.find(0x10024) == &f<6> && code.find(0x10024) == nullptr);
}

// A thread keeps what it found. Here every address was asked for before the table changed under it.
TEST_CASE(what_a_thread_remembers) {
    static const A64Entry rows[] = {{0x0, &f<1>}, {0x10, &f<2>}}, others[] = {{0x0, &f<3>}, {0x10, &f<4>}};
    static const A64Module a = module_of("a", rows, 0x1000), b = module_of("b", others, 0x1000);
    A64Code code, second;
    second.attach(b, 0x10000);                                              // another table with the same addresses, asked in turns
    const auto both = [&](A64Function x, A64Function y) {
        for (int n = 0; n < 3; ++n) CHECK(code.find(0x10000) == x && code.find(0x10010) == y && second.find(0x10000) == &f<3> && second.find(0x10010) == &f<4>);
    };
    both(nullptr, nullptr);
    code.attach(a, 0x10000);
    both(&f<1>, &f<2>);
    code.set(0x10010, &f<8>);
    both(&f<1>, &f<8>);
    code.set(0x10010, &f<9>);
    both(&f<1>, &f<9>);
    code.set(0x10010, nullptr);
    both(&f<1>, &f<2>);
    code.detach(a);
    both(nullptr, nullptr);
    code.attach(b, 0x10000);
    both(&f<3>, &f<4>);
    // Tables that come and go in one piece of memory.
    for (int n = 0; n < 100; ++n) {
        const auto one = std::make_unique<A64Code>();
        CHECK(one->find(0x10010) == nullptr);
        one->attach(n % 2 ? a : b, 0x10000);
        CHECK(one->find(0x10010) == (n % 2 ? &f<2> : &f<4>));
    }
    // More addresses than there is room for, among them those that share a slot.
    std::vector<A64Entry> long_rows;
    for (uint32_t n = 0; n < 0x40000; ++n) long_rows.push_back({n * 4, n % 7 ? &f<1> : &f<2>});
    const A64Module large = {kA64CodeVersion, "large", 0, nullptr, 0, 0x100000, long_rows.data(), uint32_t(long_rows.size()), nullptr, 0, nullptr};
    code.attach(large, 0x7100000000);
    uint32_t wrong = 0;
    for (int again = 0; again < 2; ++again) for (const uint32_t step : {1u, 1024u, 1025u, 4099u}) for (uint32_t k = 0, n = 0; k < 0x40000; ++k, n = (n + step) % 0x40000)
        wrong += code.find(0x7100000000 + n * 4) != long_rows[n].function;
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(many) {
    // Host functions, more than the first table has room for, taken away and given again.
    A64Code code;
    const A64Function which[] = {&f<0>, &f<1>, &f<2>, &f<3>, &f<4>, &f<5>, &f<6>};
    constexpr uint32_t kFunctions = 5000;
    const auto place = [](uint32_t n) { return 0x7F1200000000 + uint64_t(n) * 16; };
    for (uint32_t n = 0; n < kFunctions; ++n) code.set(place(n), which[n % 7]);
    for (uint32_t n = 0; n < kFunctions; n += 3) code.set(place(n), nullptr);
    for (uint32_t n = 0; n < kFunctions; n += 6) code.set(place(n), which[n % 5]);
    uint32_t wrong = 0;
    for (uint32_t n = 0; n < kFunctions; ++n) wrong += code.find(place(n)) != (n % 6 == 0 ? which[n % 5] : n % 3 == 0 ? nullptr : which[n % 7]) || code.find(place(n) + 4);
    CHECK_EQ(wrong, 0u);

    // Modules, more than there is room for at first, small ones side by side and large ones over several units of the guess.
    constexpr uint32_t kModules = 100;
    static const A64Entry entries[] = {{0x20, &f<1>}, {0x3FF0, &f<2>}};
    static const A64Entry large_entries[] = {{0x0, &f<3>}, {0x02FFFFFC, &f<4>}};
    std::vector<A64Module> modules(kModules);
    std::vector<uint64_t> at(kModules);
    uint64_t next = 0x80000000;
    for (uint32_t n = 0; n < kModules; ++n) {
        const bool large = n % 10 == 7;
        modules[n] = large ? module_of("large", large_entries, 0x03000000) : module_of("small", entries, 0x4000);
        at[n] = next;
        next += modules[n].image_bytes + (n % 3 ? 0 : 0x1000);
    }
    const auto good = [&](uint32_t n, bool there) {
        const A64Module& m = modules[n];
        const uint32_t last = m.entries[1].offset;
        const A64Function a = code.find(at[n] + m.entries[0].offset), b = code.find(at[n] + last);
        return there ? a == m.entries[0].function && b == m.entries[1].function && code.module_at(at[n]) == &m && code.module_at(at[n] + m.image_bytes - 1) == &m
                     : !a && !b && !code.module_at(at[n]) && !code.module_at(at[n] + m.image_bytes - 1);
    };
    for (uint32_t k = 0; k < kModules; ++k) code.attach(modules[k * 37 % kModules], at[k * 37 % kModules]);
    for (uint32_t n = 0; n < kModules; ++n) CHECK(good(n, true));
    for (uint32_t n = 0; n < kModules; n += 2) code.detach(modules[n]);
    for (uint32_t n = 0; n < kModules; ++n) CHECK(good(n, n % 2));
    for (uint32_t n = 1; n < kModules; n += 2) code.detach(modules[n]);
    for (uint32_t n = 0; n < kModules; ++n) CHECK(good(n, false));
}

// Lists of every shape, against a plain search.
TEST_CASE(every_place) {
    uint32_t random = 1;
    const auto next = [&] { return (random = random * 1664525 + 1013904223) >> 8; };
    for (const uint32_t spread : {1u, 3u, 40u, 700u}) {
        std::vector<A64Entry> entries;
        uint32_t at = spread == 1 ? 0 : next() % spread * 4;
        while (at < 0x20000) { entries.push_back({at, next() % 2 ? &f<1> : &f<2>}); at += (1 + next() % spread) * 4; }
        const A64Module m = {kA64CodeVersion, "m", 0, nullptr, 0, 0x20000, entries.data(), uint32_t(entries.size()), nullptr, 0, nullptr};
        A64Code code;
        code.attach(m, 0x5000);
        uint32_t wrong = 0, i = 0;
        for (uint32_t offset = 0; offset < 0x20000; ++offset) {
            const bool here = i < entries.size() && entries[i].offset == offset;
            wrong += code.find(0x5000 + offset) != (here ? entries[i++].function : nullptr);
        }
        CHECK_EQ(wrong, 0u);
        CHECK_EQ(i, entries.size());
    }
}

TEST_CASE(what_cannot_be) {
    static const A64Entry rows[] = {{0x0, &f<1>}, {0x10, &f<2>}}, wrong_order[] = {{0x10, &f<1>}, {0x0, &f<2>}}, twice[] = {{0x10, &f<1>}, {0x10, &f<2>}}, outside[] = {{0x10, &f<1>}, {0x1000, &f<2>}},
                          crooked[] = {{0x12, &f<1>}}, none[] = {{0x10, nullptr}};
    A64Code code;
    A64Module old = module_of("old", rows, 0x1000);
    old.version = kA64CodeVersion + 1;
    CHECK(has(stopped([&] { code.attach(old, 0x10000); }), "made by another version"));
    const A64Module bad[] = {module_of("bad", wrong_order, 0x1000), module_of("bad", twice, 0x1000), module_of("bad", outside, 0x1000), module_of("bad", crooked, 0x1000), module_of("bad", none, 0x1000)};
    for (const A64Module& m : bad) CHECK(has(stopped([&] { code.attach(m, 0x10000); }), "the list of functions of bad is wrong"));
    const A64Module a = module_of("a", rows, 0x1000), b = module_of("b", rows, 0x2000);
    code.attach(a, 0x10000);
    for (const uint64_t at : {0x10000, 0x10FF0, 0xF000, 0xE004}) CHECK(has(stopped([&] { code.attach(b, at); }), "b cannot be at"));
    CHECK(has(stopped([&] { code.attach(b, 0x10800); }), "a is at 10000 (0x1000 bytes)"));
    CHECK(has(stopped([&] { code.attach(b, 0x20002); }), "multiples of 4"));
    CHECK(has(stopped([&] { code.set(0, &f<1>); }), "address 0"));
    CHECK(code.find(0x10010) == &f<2> && code.module_at(0xF000) == nullptr);                                                  // and the table is as it was
    code.attach(b, 0xE000);
    code.attach(a, 0x10800);                                                // over its own old place
    CHECK(code.find(0x10810) == &f<2> && code.find(0x10010) == nullptr && code.find(0xE010) == &f<2>);
}

TEST_CASE(names) {
    static const A64Entry rows[] = {{0x100, &f<1>}};
    static const A64Module module = module_of("main", rows, 0x1000);
    A64Code code;
    code.attach(module, 0x7100000000);
    CHECK(is(code.describe(0x7100000124), "main+0x124") && is(code.describe(0x1234), "0x1234"));
    // An import that nobody has: an address of its own, with a name and without a function.
    code.name(0x7F0000000020, "nn::fs::OpenFile, which main imports");
    Thread t(code);
    t.c.x[30] = 0x7100000204;
    const std::string said = stopped([&] { a64_go(t.c, 0x7F0000000020); });
    CHECK(has(said, "nn::fs::OpenFile, which main imports") && has(said, "called from main+0x204"));
    CHECK(has(stopped([&] { a64_go(t.c, 0x7100000122); }), "no instruction, main+0x122"));
    // In a module the sentence says which option helps.
    CHECK(has(stopped([&] { a64_go(t.c, 0x7100000120); }), "the options of main want entries = [0x120]"));
}

// ---- a chain of functions of the guest with frame records, as the guest's compiler writes them
static uint64_t g_main;
template <uint32_t frame, class F> static void framed(A64Context& c, const F& body) {
    c.x[31] -= frame;
    poke(c.x[31], c.x[29]), poke(c.x[31] + 8, c.x[30]);
    c.x[29] = c.x[31];
    body();
    c.x[29] = peek<uint64_t>(c.x[31]), c.x[30] = peek<uint64_t>(c.x[31] + 8);
    c.x[31] += frame;
}
static void call(A64Context& c, uint64_t target, uint64_t back) { c.x[30] = back; a64_go(c, target); }

TEST_CASE(backtraces) {
    A64Code code;
    static const A64Entry rows[] = {
        {0x100, [](A64Context& c) { framed<32>(c, [&] { call(c, g_main + 0x200, g_main + 0x110); }); }},                                       // calls the next one
        {0x200, [](A64Context& c) { framed<48>(c, [&] { c.x[0] = 3; call(c, g_main + 0x300, g_main + 0x220); }); }},
        {0x300, [](A64Context& c) { framed<16>(c, [&] { if (c.x[0]--) call(c, g_main + 0x300, g_main + 0x330); else call(c, 0x7F0000000040, g_main + 0x33C); }); }},       // itself, then the host
        {0x400, [](A64Context& c) { framed<16>(c, [&] { call(c, 0xDEAD0000, g_main + 0x404); }); }},
    };
    static const A64Module module = module_of("main", rows, 0x1000);
    g_main = 0x7100000000;
    code.attach(module, g_main);
    code.set(0x7F0000000040, [](A64Context& c) { a64_call(c, g_main + 0x400, 5); });
    Thread t(code);
    t.c.x[19] = 0x1919;
    const std::string said = stopped([&] { a64_start(t.c, g_main + 0x100); });
    CHECK(has(said, "a call to a place where no translated code begins, 0xdead0000 (dead0000; called from main+0x404)"));
    CHECK(has(said, "0000000000001919"));
    const char* const wanted[] = {"  from the host, frame ", "  from main+0x330, frame ", "  ... the same 2 more times\n", "  from main+0x220, frame ", "  from main+0x110, frame ", "  from the host, frame "};
    size_t at = 0;
    for (const char* line : wanted) { at = said.find(line, at); CHECK(at != std::string::npos); if (at == std::string::npos) { std::printf("  no \"%s\" in\n%s\n", line, said.c_str()); break; } at += 1; }

    // x29 may be anything: a number, an address where nothing is, a record that leads back.
    const auto of = [&](uint64_t frame) { t.c.x[29] = frame; return a64_backtrace(t.c); };
    CHECK(has(of(0x1231), "no frame record at 1231") && has(of(0x10), "no frame record at 10") && has(of(0xFFFFFFFFFFFFFFF0), "no frame record at fffffffffffffff0"));
    const uint64_t sp = t.top() - 256;
    poke(sp, sp + 32), poke(sp + 8, g_main + 0x44), poke(sp + 32, sp), poke(sp + 40, g_main + 0x48);
    CHECK(has(of(sp), "main+0x48") && has(of(sp), "below"));
    poke(sp + 32, sp + 64), poke(sp + 72, uint64_t(0));                     // the first function of a thread has no caller
    const std::string ends = of(sp);
    CHECK(has(ends, "main+0x48") && ends.find("below") == std::string::npos && ends.find("no frame record") == std::string::npos);
    for (uint64_t n = 0; n < 40; ++n) poke(sp - 1024 + n * 16, sp - 1024 + n * 16 + 16), poke(sp - 1024 + n * 16 + 8, g_main + n * 4);
    const std::string longer = of(sp - 1024);                               // 24 of them, and no more
    CHECK(has(longer, "main+0x5c") && has(longer, "... and more") && longer.find("main+0x60") == std::string::npos);
}

// ---- starts, ends, and what a call from the host leaves behind
struct Held { int& n; explicit Held(int& v) : n(v) { ++n; } ~Held() { --n; } };
static int g_held, g_passed;
TEST_CASE(threads_that_end) {
    A64Code code;
    // Three functions of the host wait, each for a function of the guest; the last one ends the thread.
    static const A64Entry rows[] = {{0x100, [](A64Context& c) { framed<32>(c, [&] { call(c, 0x7F0000000050, g_main + 0x110); ++g_passed; }); }}};
    static const A64Module module = module_of("main", rows, 0x1000);
    g_main = 0x7100000000;
    code.attach(module, g_main);
    code.set(0x7F0000000050, &a64_host<+[](A64Context& c, int32_t depth) -> int32_t {
        const Held held(g_held);
        if (depth == 0) return 7;
        if (depth == 1) { CHECK_EQ(g_held, 3); throw A64ThreadEnd{}; }
        const int32_t r = a64_call<int32_t>(c, g_main + 0x100, depth - 1);
        ++g_passed;
        return r;
    }>);
    Thread t(code);
    const uint64_t sp = t.c.x[31];
    t.c.x[0] = 3;
    CHECK(!a64_start(t.c, g_main + 0x100));
    CHECK(g_held == 0 && g_passed == 0);
    t.c.x[31] = sp, t.c.x[0] = 0;
    CHECK(a64_start(t.c, g_main + 0x100));                                  // the same function, and it comes back
    CHECK(g_passed == 1 && t.c.x[0] == 7 && t.c.x[31] == sp && t.c.x[30] == kA64HostAddress);
}
TEST_CASE(what_a_call_leaves) {
    A64Code code;
    Thread t(code);
    A64Context& c = t.c;
    const uint64_t sp = c.x[31];
    code.set(0x100, [](A64Context& k) { CHECK_EQ(k.x[30], kA64HostAddress); k.x[30] = 5; });
    c.x[30] = 0x1234;
    a64_enter(c, 0x100);
    CHECK(c.x[30] == 0x1234 && c.x[31] == sp);
    code.set(0x100, [](A64Context& k) { k.x[31] -= 16; });                  // keeps a piece of the stack
    code.name(0x100, "the callback");
    CHECK(has(stopped([&] { a64_enter(c, 0x100); }), "came back with another stack pointer, the callback"));
}

// ---- a jump to the middle of a function that no longer runs
TEST_CASE(nobody_waits) {
    static const A64Entry rows[] = {{0x100, [](A64Context& c) { framed<32>(c, [&] { call(c, g_main + 0x220, g_main + 0x110); }); }}, {0x200, &f<1>}};
    static const A64ResumePoint points[] = {{0x220, 0x200}};
    static const A64Module module = module_of("main", rows, points, 0x1000);
    A64Code code;
    g_main = 0x7100000000;
    code.attach(module, g_main);
    Thread t(code);
    const std::string said = stopped([&] { a64_start(t.c, g_main + 0x100); });
    CHECK(has(said, "a jump into the middle of a function that does not run any more, to main+0x220") && has(said, "from the host"));
    bool passed = false;                                                    // a call from inside a host function lets it through: a function further out may wait
    try { a64_call(t.c, g_main + 0x100); } catch (const A64Resume& r) { passed = r.target == g_main + 0x220; }
    CHECK(passed);
    t.c.x[30] = 0;
    CHECK(has(stopped([&] { a64_go(t.c, g_main + 0x224); }), "no translated code begins, main+0x224"));
}

// A console may answer the stop itself, and its answer gets the numbers.
static uint64_t g_stop[3];
TEST_CASE(the_consoles_own_stop) {
    A64Code code;
    A64Host host = a64_default_host();
    host.stop = [](A64Context&, A64Stop why, uint64_t address, uint64_t what) { g_stop[0] = uint64_t(why), g_stop[1] = address, g_stop[2] = what; throw 5; };
    Thread t(code, host);
    int thrown = 0;
    try { a64_start(t.c, 0x9000); } catch (int v) { thrown = v; }
    CHECK(thrown == 5 && g_stop[0] == uint64_t(A64Stop::NoFunction) && g_stop[1] == 0x9000);
    try { a64_start(t.c, 0x9001); } catch (int) { ++thrown; }
    CHECK(thrown == 6 && g_stop[0] == uint64_t(A64Stop::BadCall));
}

TEST_MAIN_BEGIN
RUN(modules_and_host_functions);
RUN(what_a_thread_remembers);
RUN(many);
RUN(every_place);
RUN(what_cannot_be);
RUN(names);
RUN(backtraces);
RUN(threads_that_end);
RUN(what_a_call_leaves);
RUN(nobody_waits);
RUN(the_consoles_own_stop);
TEST_MAIN_END
