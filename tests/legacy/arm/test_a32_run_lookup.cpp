// The table of functions: modules that come and go, host functions over them, code that is loaded anywhere, and several modules at one address, of which the one answers whose
// bytes are in memory. At the end what a look costs.
#include "a32/landing/hand.hpp"

#include <chrono>
#include <memory>

using namespace hand;

template <uint32_t n> static void f(A32Context& c, uint8_t*) { c.r[0] = n; c.r[15] = c.r[14]; }

static uint32_t crc32(const uint8_t* p, size_t n) {                         // zlib's, a bit at a time
    uint32_t crc = ~0u;
    while (n--) { crc ^= *p++; for (int k = 0; k < 8; ++k) crc = crc & 1 ? crc >> 1 ^ 0xEDB88320u : crc >> 1; }
    return ~crc;
}

TEST_CASE(modules_and_host_functions) {
    static const A32Entry one[] = {{0x1000, &f<1>}, {0x2000, &f<2>}, {0x2005, &f<3>}}, two[] = {{0x2000, &f<4>}, {0x3000, &f<5>}};
    static const A32Module first = module_of("first", one), second = module_of("second", two);
    A32Code code;
    CHECK(code.find(0x1000) == nullptr && code.modules().empty() && code.candidates(0x1000).empty());
    code.attach(first);
    code.attach(second);
    CHECK(code.find(0x1000) == &f<1> && code.find(0x2000) == &f<4> && code.find(0x2005) == &f<3> && code.find(0x3000) == &f<5>);
    CHECK(code.find(0x2004) == nullptr && code.find(0x1004) == nullptr && code.find(0) == nullptr);
    std::vector<A32Code::Candidate> both = code.candidates(0x2000);
    CHECK_EQ(both.size(), 2u);
    CHECK(both.size() == 2 && both[0].module == &second && both[0].index == 0 && both[1].module == &first && both[1].index == 1);
    CHECK(code.present(both[1]));
    code.set(0x2000, &f<9>);                                                // the host's goes before all of them, whenever they come
    code.set(0x5000, &f<8>);
    code.attach(first);                                                     // once more: now it is the later one
    CHECK_EQ(code.modules().size(), 2u);
    CHECK(code.find(0x2000) == &f<9> && code.find(0x5000) == &f<8>);
    both = code.candidates(0x2000);
    CHECK(both.size() == 2 && both[0].module == &first);
    code.set(0x2000, nullptr);
    code.set(0x7000, nullptr);
    CHECK(code.find(0x2000) == &f<2> && code.find(0x7000) == nullptr);
    code.detach(first);
    code.detach(first);
    CHECK(code.find(0x2000) == &f<4> && code.find(0x1000) == nullptr && code.find(0x5000) == &f<8> && code.modules().size() == 1);
    code.set(0x2000, &f<7>);
    code.detach(second);
    CHECK(code.find(0x2000) == &f<7> && code.find(0x3000) == nullptr);

    A32Module old = first;
    old.version = kA32CodeVersion + 1;
    CHECK(has(stopped([&] { code.attach(old); }), "made by another version"));
}

TEST_CASE(places) {
    static const A32Entry rows[] = {{0x1000, &f<1>}, {0x1010, &f<1>}, {0x1020, &f<1>}, {0x1101, &f<2>}, {0x1200, &f<3>}};
    static const A32Module module = module_of("rom", rows);
    A32Code code;
    code.attach(module);
    CHECK(!code.landing(0x1000) && code.landing(0x1010) && code.landing(0x1020) && !code.landing(0x1101) && !code.landing(0x1200) && !code.landing(0x1008));
    CHECK(code.at(0x1018).key == 0x1010 && code.at(0x1018).function == &f<1> && code.at(0x1100).key == 0x1101 && code.at(0x1145).key == 0x1101 && code.at(0x1204).key == 0x1200);
    CHECK(code.at(0x0FFC).module == nullptr && code.at(0x9000).module == nullptr);
    CHECK(is(code.describe(0x1144), "00001144 (rom, 0x44 behind 00001100)"));
    CHECK(is(code.describe(0x1200), "00001200 (rom)"));
    CHECK(is(code.describe(0x0800), "00000800"));
    code.set(0x1010, &f<9>);
    CHECK(!code.landing(0x1010));
}

// A module that is loaded where the game wants it (CRO): twice, at two places.
TEST_CASE(relocatable) {
    static uint32_t s_base;
    static const A32Entry rows[] = {{0x100, &f<1>}, {0x201, &f<2>}};
    static const A32Extent extents[] = {{0x100, 8, 1}, {0x200, 8, 1}};
    static const A32Module module = {kA32CodeVersion, "cro", Isa::V6K, 0, -1, 0, rows, 2, extents, &s_base};
    A32Code code;
    code.compare([](const void*, uint32_t, void*, uint32_t) { return false; }, nullptr);
    s_base = 0x00500000;
    code.attach(module);
    CHECK(code.find(0x00500100) == &f<1> && code.find(0x00500201) == &f<2> && code.find(0x100) == nullptr);        // not compared: the loader changed its words
    CHECK_EQ(code.at(0x00500110).key, 0x00500100u);
    s_base = 0;                                                             // the game threw it away, and the bridge says so before or after
    code.detach(module);
    CHECK(code.find(0x00500100) == nullptr && code.candidates(0x00500201).empty());
    for (uint32_t n = 1; n < 2000; ++n) {
        s_base = 0x00500000 + n * 0x1000;
        code.attach(module);
        CHECK(code.find(s_base + 0x100) == &f<1> && code.find(s_base - 0x1000 + 0x100) == nullptr);
        code.detach(module);
    }
}

// ---- overlays: three modules over the same kilobytes. `a` and `b` have the same first function; `c` begins in the middle of them.
struct Overlay { std::vector<uint8_t> bytes; std::vector<A32Entry> entries; std::vector<A32Extent> extents; A32Module module; };
static void make(Overlay& o, const char* name, uint32_t address, uint8_t seed, std::vector<A32Function> functions, bool same_first) {
    o.bytes.resize(functions.size() * 0x100);
    for (size_t i = 0; i < o.bytes.size(); ++i) o.bytes[i] = uint8_t(i * 7 + (same_first && i < 0x100 ? 0 : seed * 37 + i / 256 * 11));      // no two alike but those
    for (uint32_t n = 0; n < functions.size(); ++n) {
        const uint32_t at = address + n * 0x100;
        const A32Extent extent = {at, 0x90 + n, crc32(o.bytes.data() + size_t(n) * 0x100, 0x90 + n)};
        o.entries.push_back({at, functions[n]});
        o.extents.push_back(extent);
        o.entries.push_back({at + 0x10, functions[n]});                     // a landing of the same function
        o.extents.push_back(extent);
    }
    o.module = {kA32CodeVersion, name, Isa::V5TE, 0, seed, 0, o.entries.data(), uint32_t(o.entries.size()), o.extents.data(), nullptr};
}
static uint32_t g_reads;
TEST_CASE(overlays) {
    Machine m;
    Overlay a, b, c;
    make(a, "a", kRam + 0x1000, 1, {&f<10>, &f<11>, &f<12>, &f<13>}, true);
    make(b, "b", kRam + 0x1000, 2, {&f<20>, &f<21>, &f<22>, &f<23>}, true);
    make(c, "c", kRam + 0x1200, 3, {&f<30>, &f<31>, &f<32>}, false);
    static const A32Entry fixed[] = {{kRam + 0x2000, &f<1>}};
    static const A32Module program = module_of("program", fixed);
    for (const A32Module* const module : {&program, static_cast<const A32Module*>(&a.module), static_cast<const A32Module*>(&b.module), static_cast<const A32Module*>(&c.module)}) m.code.attach(*module);
    const uint32_t first = kRam + 0x1000, second = first + 0x100, third = first + 0x200, fifth = first + 0x400;
    CHECK(m.code.find(first) == &f<20> && m.code.find(third) == &f<30>);    // nobody compares yet: the later one

    m.code.compare([](const void* from, uint32_t address, void* out, uint32_t bytes) { ++g_reads; return a32_read_pages(from, address, out, bytes); }, &m.c);
    CHECK(m.code.find(first) == nullptr && m.code.find(second) == nullptr && m.code.find(third) == nullptr && m.code.find(kRam + 0x2000) == &f<1>);
    CHECK_EQ(m.code.candidates(third).size(), 3u);
    const auto put = [&](const Overlay& o, uint32_t address) {
        std::copy(o.bytes.begin(), o.bytes.end(), m.ram.begin() + std::ptrdiff_t(address - kRam));
        a32_wrote_code(m.c, address, uint32_t(o.bytes.size()));
    };
    const auto calls = [&](uint32_t key) { return a32_call(m.c, nullptr, key); };       // through the context's own answers as well
    put(a, first);
    CHECK(calls(first) == 10 && calls(first + 0x10) == 10 && calls(second) == 11 && calls(third) == 12);
    CHECK(m.code.landing(first + 0x10) && !m.code.landing(first));
    put(b, first);
    CHECK(calls(first) == 20 && calls(second) == 21 && calls(third) == 22);              // `first` has the bytes of both, and the others say who is there
    put(c, third);                                                          // over the second half of b
    CHECK(calls(first) == 20 && calls(second) == 21 && calls(third) == 30 && calls(fifth) == 32);
    CHECK(is(m.code.describe(third + 4), "00101204 (c, 0x4 behind 00101200)"));
    put(a, first);                                                          // and a over both; the last function of c is still there, and games call into what they unloaded
    CHECK(calls(first) == 10 && calls(second) == 11 && calls(third) == 12 && calls(fifth) == 32);

    // what was compared is not compared again, and a write forgets no more than it has to
    g_reads = 0;
    for (int n = 0; n < 100; ++n) { a32_forget(m.c); calls(second); }
    CHECK_EQ(g_reads, 0u);
    m.ram[0x1000 + 0x1F0] ^= 1;                                             // in the block of `second`, behind its last byte
    a32_wrote_code(m.c, kRam + 0x11F0, 1);
    CHECK_EQ(calls(second), 11u);
    CHECK(g_reads > 0);
    g_reads = 0;
    CHECK_EQ(calls(third), 12u);
    CHECK_EQ(g_reads, 0u);
    CHECK(!m.code.forget(kRam + 0x1800, 0x100) && !m.code.forget(kRam + 0x8000, 4) && !m.code.forget(kRam, 0x1000));       // no code there
    CHECK(m.code.forget(second, 1) && !m.code.forget(second, 1));           // nothing was given since
    a32_forget(m.c);
    m.ram[0x1100] ^= 1;                                                     // the program changed the function itself
    a32_wrote_code(m.c, second, 1);
    const std::string said = stopped([&] { calls(second); });
    CHECK(has(said, "00101100") && has(said, "2 modules have a function there (b, a)") && has(said, "are those of none"));
    m.code.compare(nullptr, nullptr);
    a32_forget(m.c);
    CHECK_EQ(calls(second), 21u);
}

// ---- what a look costs. Printed, for the README, and held against a limit that only a mistake reaches
template <class F> static double nanoseconds(uint32_t times, F&& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / times;
}
TEST_CASE(cost) {
    constexpr uint32_t kRows = 100000, kLooks = 2000000, kOverlays = 130, kEach = 400;
    std::vector<A32Entry> rows;
    uint32_t at = 0x00200000;
    for (uint32_t n = 0; n < kRows; ++n, at += 16 + (n * 2654435761u >> 26) * 4) rows.push_back({at, n % 3 ? &f<1> : &f<2>});
    const A32Module large = {kA32CodeVersion, "large", Isa::V6K, 0, -1, 0, rows.data(), kRows, nullptr, nullptr};
    Machine m;
    std::printf("  attach: %.0f ns for each of %u functions\n", nanoseconds(kRows, [&] { m.code.attach(large); }), kRows);
    uint32_t found = 0;
    const auto looks = [&](uint32_t spread) {
        for (uint32_t n = 0, i = 0; n < kLooks; ++n, i = i * 1664525 + 1013904223) found += m.code.find(rows[(i >> 8) % spread].key) != nullptr;
    };
    const double near = nanoseconds(kLooks, [&] { looks(2000); }), far = nanoseconds(kLooks, [&] { looks(kRows); });
    const double cached = nanoseconds(kLooks, [&] { for (uint32_t n = 0; n < kLooks; ++n) found += a32_find(m.c, rows[n % 64].key) != nullptr; });
    std::printf("  find: %.1f ns among 2000 functions, %.1f ns among all; %.1f ns with the context's own answers\n", near, far, cached);

    // a Nintendo DS title: overlays in groups that share their addresses
    std::vector<uint8_t> bytes(0x10000);
    for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = uint8_t(i * 31 >> 3);
    std::copy(bytes.begin(), bytes.end(), m.ram.begin() + 0x10000);
    std::vector<std::unique_ptr<Overlay>> overlays;
    for (uint32_t o = 0; o < kOverlays; ++o) {
        overlays.push_back(std::make_unique<Overlay>());
        Overlay& v = *overlays.back();
        for (uint32_t n = 0; n < kEach; ++n) {
            const uint32_t offset = n * 160;
            v.entries.push_back({kRam + 0x10000 + offset, &f<3>});
            v.extents.push_back({kRam + 0x10000 + offset, 160, crc32(bytes.data() + offset, 160) ^ (o == 77 || n % 10 == 0 ? 0 : 1)});    // a tenth of all is common
        }
        v.module = {kA32CodeVersion, "overlay", Isa::V5TE, 0, int32_t(o), 0, v.entries.data(), kEach, v.extents.data(), nullptr};
        m.code.attach(v.module);
    }
    m.code.compare(&a32_read_pages, &m.c);
    const auto all = [&] { for (uint32_t n = 0; n < kEach; ++n) found += m.code.find(kRam + 0x10000 + n * 160) != nullptr; };
    const double first = nanoseconds(kEach, all), again = nanoseconds(kEach, all);
    std::printf("  %u overlays at one address: %.0f ns for the first look at a function, %.0f ns for the next ones\n", kOverlays, first, again);
    CHECK_EQ(found, 3 * kLooks + 2 * kEach);
    CHECK(near < 2000 && far < 4000 && cached < 1000);
}

TEST_MAIN_BEGIN
RUN(modules_and_host_functions);
RUN(places);
RUN(relocatable);
RUN(overlays);
RUN(cost);
TEST_MAIN_END
