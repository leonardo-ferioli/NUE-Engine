// The window a title lives in: addresses, pages, physical memory at several addresses, and readers from outside. What can be done with a page is asked of the system, not
// of the layer's own books. Most cases run twice: with the memory of this host that can be shown twice, and with the one over nue/vm.h that cannot.
#include "nue_test.h"

#include "memory/window.hpp"
#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/x64/dispatch.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

using namespace nue::legacy::ps4;
using nue::legacy::ps4::memory::Access;
using nue::legacy::ps4::memory::Range;
using nue::legacy::ps4::memory::RangeSet;
using nue::legacy::ps4::memory::Window;

namespace {

constexpr uint64_t kMiB = 1 << 20, kGiB = 1ull << 30;
constexpr uint32_t kRead = kCpuRead, kBoth = kCpuRead | kCpuWrite;

void* pointer(uint64_t address) { return reinterpret_cast<void*>(static_cast<uintptr_t>(address)); }
uint64_t get(uint64_t address) { return *static_cast<const volatile uint64_t*>(pointer(address)); }
void put(uint64_t address, uint64_t value) { *static_cast<volatile uint64_t*>(pointer(address)) = value; }
void mark(uint64_t page, uint64_t value) { put(page, value); put(page + kPage - 8, value); }
bool marked(uint64_t page, uint64_t value) { return get(page) == value && get(page + kPage - 8) == value; }
void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
template <typename F> bool soon(F&& what) {                             // a loaded machine is slow; one that hangs is not waited for
    for (int i = 0; i < 20000; ++i) { if (what()) return true; nap(1); }
    return false;
}

// What the system lets this process do with a page.
#if defined(_WIN32)
Access host_access(uint64_t address) {
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(pointer(address), &m, sizeof m) || m.State != MEM_COMMIT) return Access::None;
    return m.Protect == PAGE_READWRITE ? Access::ReadWrite : m.Protect == PAGE_READONLY ? Access::Read : Access::None;
}
#else
Access host_access(uint64_t address) {                                  // the kernel copies the byte out, and back in: what it may not do is an error, not a signal
    static const int* ends = [] { static int e[2]; if (pipe(e)) std::abort(); fcntl(e[0], F_SETFL, O_NONBLOCK); return e; }();
    if (write(ends[1], pointer(address), 1) != 1) return Access::None;
    if (read(ends[0], pointer(address), 1) == 1) return Access::ReadWrite;
    char byte;
    return read(ends[0], &byte, 1) == 1 ? Access::Read : Access::None;
}
#endif

std::unique_ptr<Window> make_window(bool aliases, uint64_t size = 64 * kMiB, uint64_t physical = 16 * kMiB) {
    SpaceConfig config;
    config.size = size;
    config.physical_bytes = physical;
    config.aliases = aliases;
    auto w = std::make_unique<Window>();
    std::string error;
    CHECK(w->create(config, &error));
    if (!error.empty()) std::printf("  %s\n", error.c_str());
    CHECK_EQ(w->space().size, size);
    if (!aliases) CHECK(!w->space().aliases);
    return w;
}

}  // namespace

TEST_CASE(this_host) {
    std::string error;
    CHECK(create_space({}, &error));
    const Space& s = space();
    std::printf("  window: %llx, %llu GiB, console addresses %d, aliases %d\n", (unsigned long long)s.base, (unsigned long long)(s.size >> 30), s.console_addresses, s.aliases);
#if defined(_WIN32) || defined(__linux__)
    CHECK(s.aliases);
#endif
    CHECK(s.physical_bytes == 5248 * kMiB && s.base + s.size <= kGpuAddressLimit);
    const std::vector<AddressRange> missing = missing_addresses();
    CHECK_EQ(s.console_addresses, missing.empty());
    for (const AddressRange& m : missing) std::printf("  taken by the host: %llx, %llu KiB\n", (unsigned long long)m.address, (unsigned long long)(m.size >> 10));

    // the addresses a title chooses: each is given, unless it is one of those
    int given = 0, asked = 0;
    for (uint64_t at = kUserArea; at < kUserAreaEnd; at += 0x2FFFF4000ull) {
        ++asked;
        const bool hole = std::any_of(missing.begin(), missing.end(), [&](const AddressRange& m) { return m.address < at + 3 * kPage && at < m.address + m.size; });
        if (hole) continue;
        CHECK(range_is_free(at, 3 * kPage));
        CHECK_EQ(reserve_range(at, 3 * kPage, 0, true), at);
        CHECK(!range_is_free(at + kPage, kPage));
        CHECK(commit_pages(at + kPage, kPage, kBoth));
        put(at + 2 * kPage - 8, at);
        CHECK(get(at + 2 * kPage - 8) == at && host_access(at) == Access::None && host_access(at + 2 * kPage) == Access::None);
        release_range(at, 3 * kPage);
        CHECK(host_access(at + kPage) == Access::None);
        ++given;
    }
    uint64_t lost = 0;
    for (const AddressRange& m : missing) lost += m.size;
    std::printf("  %d of %d fixed addresses given, %llu MiB of the user area missing\n", given, asked, (unsigned long long)(lost >> 20));
#if defined(_WIN32)
    CHECK(lost < (kUserAreaEnd - kUserArea) / 16 && given >= asked * 15 / 16);          // the stacks of this process are there, and little else
#elif defined(__linux__) && !defined(__ANDROID__)
    CHECK(s.console_addresses && given == asked);                       // with 47 bits or more, all that a process has of its own is far above
#else
    CHECK(given > 0);
#endif

    // a program linked at 0x400000: there or nowhere
    const uint64_t program = reserve_range(0x400000, 5 * kPage, 0, true);
    std::printf("  0x400000: %s\n", program ? "given" : "the host has something there");
    CHECK(program == 0 || program == 0x400000);
    if (program) {
        CHECK(!range_is_free(program, 5 * kPage));
        CHECK(commit_pages(program, 5 * kPage, kBoth));
        mark(program + 4 * kPage, 7);
        CHECK(marked(program + 4 * kPage, 7));
        release_range(program, 5 * kPage);
        CHECK(range_is_free(program, 5 * kPage));
        CHECK_EQ(reserve_range(program + kPage, kPage, 0, true), program + kPage);
        release_range(program + kPage, kPage);
    }

    // the last page of the physical memory is there, and nothing after it
    const uint64_t at = reserve_range(0, 2 * kPage, 0, false);
    CHECK(at && map_physical(at, kPage, s.physical_bytes - kPage, kBoth));
    mark(at, 9);
    CHECK(!map_physical(at + kPage, 2 * kPage, 0, kBoth));              // half of it is not reserved
    CHECK(!map_physical(at + kPage, kPage, s.physical_bytes, kBoth));
    CHECK(!map_physical(at, 2 * kPage, s.physical_bytes - kPage, kBoth) && marked(at, 9));
    CHECK(unmap_physical(at, kPage));
    release_range(at, 2 * kPage);
}

TEST_CASE(refusals) {
    std::string error;
    CHECK(memory::host_page_fits(4096, &error) && memory::host_page_fits(16384, &error) && error.empty());
    CHECK(!memory::host_page_fits(65536, &error) && error.find("64 KiB") != std::string::npos && error.find("16 KiB") != std::string::npos);
    Window w;
    CHECK_EQ(w.space().size, 0);
    CHECK_EQ(w.reserve(0, kPage, 0, false), 0);
    CHECK(!w.commit(kUserArea, kPage, kBoth) && !w.map(kUserArea, kPage, 0, kBoth) && !w.decommit(kUserArea, kPage) && !w.is_free(kUserArea, kPage));
    SpaceConfig config;
    const AddressRange impossible[] = {{kUserArea + 0x4001, kMiB}, {kGpuAddressLimit, kMiB}, {kGpuAddressLimit - kMiB, 2 * kMiB}};
    for (const AddressRange& place : impossible) {
        config.base = place.address;
        config.size = place.size;
        error.clear();
        CHECK(!w.create(config, &error) && !error.empty() && w.space().size == 0);
    }
    config.base = 0;
    config.size = 4 * kMiB;
    CHECK(w.create(config, &error));                                    // after a refusal another place can be tried, and after that it stays
    const uint64_t base = w.space().base;
    CHECK(w.create({}, &error) && w.space().base == base && w.space().size == 4 * kMiB);

    const uint64_t a = w.reserve(0, 4 * kPage, 0, false);
    CHECK(!w.commit(a + 4096, kPage, kBoth) && !w.commit(a, kPage + 4096, kBoth) && !w.commit(a, 0, kBoth) && !w.map(a, kPage, 4096, kBoth));
    CHECK(!w.commit(a, 5 * kPage, kBoth) && !w.protect(a, kPage, kRead) && !w.unmap(a, kPage) && w.decommit(a, kPage));
    CHECK(w.commit(a, kPage, kBoth) && !w.unmap(a, kPage) && !w.protect(a, 2 * kPage, 0));
    CHECK(marked(a, 0));
    int inside = 5;
    CHECK(w.hold(&inside, sizeof inside, [&] { ++inside; }) && w.hold(nullptr, 0, [&] { ++inside; }) && inside == 7);      // the host's own memory
    CHECK(!w.hold(pointer(~0ull - 4), 16, [&] { ++inside; }) && inside == 7);
}

TEST_CASE(small_address_spaces) {
    const auto place = [](std::vector<Range> gaps, bool top) { return memory::place_among_others(gaps, top); };
    // Android with 39 bits: one gap up to the libraries; and one more above the program, which is room enough
    Range r = place({{4 * kGiB, 440 * kGiB}, {445 * kGiB, 446 * kGiB}}, true);
    CHECK(r.first == 4 * kGiB && r.end == (440 - 63) * kGiB);
    r = place({{4 * kGiB, 340 * kGiB}, {360 * kGiB, 440 * kGiB}}, true);
    CHECK(r.first == 4 * kGiB && r.end == 340 * kGiB);
    // iOS: some 15 GiB in all, and the system looks from below
    r = place({{4 * kGiB, 5 * kGiB}, {7 * kGiB, 15 * kGiB}}, false);
    CHECK(r.first == 9 * kGiB && r.end == 15 * kGiB);
    CHECK_EQ(place({}, true).size(), 0);
}

TEST_CASE(ranges) {                                                     // against one flag per place
    std::mt19937_64 random(1);
    RangeSet set;
    bool there[64] = {};
    for (int round = 0; round < 20000; ++round) {
        const uint64_t a = random() % 64, b = std::min<uint64_t>(64, a + random() % 12);
        if (random() % 2) { set.add(a, b); std::fill(there + a, there + b, true); }
        else { set.remove(a, b); std::fill(there + a, there + b, false); }
        const uint64_t c = random() % 60, d = c + 1 + random() % 4, size = 1 + random() % 6, step = 1 + random() % 5;
        CHECK_EQ(set.contains(c, d), std::all_of(there + c, there + d, [](bool x) { return x; }));
        CHECK_EQ(set.touches(c, d), std::any_of(there + c, there + d, [](bool x) { return x; }));
        uint64_t in = 0, out = 0;
        for (const Range& r : set.parts(c, d)) { in += r.size(); CHECK(set.contains(r.first, r.end)); }
        for (const Range& r : set.gaps(c, d)) { out += r.size(); CHECK(!set.touches(r.first, r.end)); }
        CHECK_EQ(in, uint64_t(std::count(there + c, there + d, true)));
        CHECK_EQ(in + out, d - c);
        uint64_t fits = ~0ull;
        for (uint64_t at = (c + step - 1) / step * step; at + size <= 64 && fits == ~0ull; at += step)
            if (std::all_of(there + at, there + at + size, [](bool x) { return x; })) fits = at;
        CHECK_EQ(set.fit(c, size, step), fits);
        if (nue_test::failures() > 20) return;
    }
}

TEST_CASE(views) {
    auto w = make_window(true);
    if (!w->space().aliases) { std::printf("  this host shows memory at one address only\n"); return; }
    const uint64_t a = w->reserve(0, 16 * kPage, 0, false), b = w->reserve(0, 16 * kPage, 0, false);
    CHECK(w->map(a, 8 * kPage, 4 * kPage, kBoth) && w->map(b, 4 * kPage, 6 * kPage, kBoth));
    for (int i = 0; i < 8; ++i) { CHECK(marked(a + i * kPage, 0)); mark(a + i * kPage, 100 + i); }
    for (int i = 0; i < 4; ++i) CHECK(marked(b + i * kPage, 102 + i));  // what one writes the other sees
    mark(b + kPage, 55);
    CHECK(marked(a + 3 * kPage, 55));
    // a third, and each with its own protection
    CHECK(w->map(b + 8 * kPage, kPage, 7 * kPage, kRead) && marked(b + 8 * kPage, 55));
    CHECK(w->protect(a + 3 * kPage, kPage, 0));
    CHECK(host_access(a + 3 * kPage) == Access::None && host_access(b + kPage) == Access::ReadWrite && host_access(b + 8 * kPage) == Access::Read);
    CHECK(!w->hold(pointer(a + 3 * kPage), 8, [] {}) && w->hold(pointer(b + kPage), 8, [] {}));
    mark(b + kPage, 56);
    CHECK(marked(b + 8 * kPage, 56));
    CHECK(w->commit(a + 3 * kPage, kPage, kGpuRead | kGpuWrite) && marked(a + 3 * kPage, 56));          // to commit what is there changes its protection only
    // one goes, the others stay
    CHECK(w->unmap(b, 4 * kPage) && marked(a + 3 * kPage, 56) && marked(b + 8 * kPage, 56));
    CHECK(host_access(b + kPage) == Access::None);
    // the same bytes twice in one row, as a ring wants them
    CHECK(w->map(b, 2 * kPage, 0, kBoth) && w->map(b + 2 * kPage, 2 * kPage, 0, kBoth));
    for (uint64_t i = 0; i < 2 * kPage; i += 8) put(b + kPage + i, i);
    CHECK(get(b) == kPage && get(b + kPage) == 0 && get(b + 3 * kPage) == 0 && get(b + 2 * kPage + 8) == kPage + 8);
}

static void content(bool aliases) {
    auto w = make_window(aliases);
    aliases = w->space().aliases;
    const uint64_t a = w->reserve(0, 32 * kPage, 0, false), b = w->reserve(0, 32 * kPage, 4 * kMiB, false);
    CHECK(w->map(a, 10 * kPage, 0, kBoth));
    for (int i = 0; i < 9; ++i) mark(a + i * kPage, 200 + i);
    if (!aliases) CHECK(!w->map(b, 2 * kPage, 9 * kPage, kBoth) && host_access(b) == Access::None && marked(a, 200));       // it is somewhere already
    CHECK(w->unmap(a, 10 * kPage) && host_access(a) == Access::None);
    CHECK(w->commit(a, 10 * kPage, kBoth) && marked(a, 0));             // these addresses have memory of their own now
    CHECK(w->map(b, 10 * kPage, 0, kRead));
    for (int i = 0; i < 9; ++i) CHECK(marked(b + i * kPage, 200 + i));
    CHECK(marked(b + 9 * kPage, 0) && host_access(b) == Access::Read);
    // out of the middle, and back somewhere else, also as the part of a larger piece
    CHECK(w->unmap(b + 3 * kPage, 4 * kPage));
    for (int i = 0; i < 10; ++i) CHECK(i >= 3 && i < 7 ? host_access(b + i * kPage) == Access::None : marked(b + i * kPage, i < 9 ? 200 + i : 0));
    CHECK(w->map(b + 20 * kPage, 2 * kPage, 4 * kPage, kBoth) && marked(b + 20 * kPage, 204) && marked(b + 21 * kPage, 205));
    CHECK(!w->unmap(b, 4 * kPage) && marked(b, 200));                   // a page of it is not mapped
    // over what is there: private memory goes for good, physical memory only from here
    mark(a, 1);
    CHECK(w->map(a, 2 * kPage, 30 * kPage, kBoth) && marked(a, 0));
    mark(a, 230);
    CHECK(w->map(a, kPage, 31 * kPage, kBoth) == aliases);              // the second page shows it still
    CHECK(w->map(a, 2 * kPage, 40 * kPage, kBoth) && marked(a, 0));
    CHECK(w->map(a, 2 * kPage, 29 * kPage, kBoth) && marked(a + kPage, 230));
    CHECK(w->map(a, 2 * kPage, 30 * kPage, kBoth) && marked(a, 230));   // a mapping over itself, moved by a page
    CHECK(w->decommit(a, 32 * kPage) && w->commit(a, kPage, kBoth) && marked(a, 0));
    CHECK(w->map(a, 2 * kPage, 30 * kPage, kRead) && marked(a, 230));
    w->release(a, 32 * kPage);
    CHECK(w->is_free(a, 32 * kPage) && w->reserve(a, 32 * kPage, 0, true) == a && host_access(a) == Access::None);
    CHECK(w->map(a + 5 * kPage, kPage, 30 * kPage, kRead) && marked(a + 5 * kPage, 230));
}
TEST_CASE(content_stays) { content(true); content(false); }

static void ends(bool aliases) {
    auto w = make_window(aliases, 8 * kMiB);
    const uint64_t base = w->space().base, size = w->space().size, last = base + size - kPage;
    CHECK(w->is_free(base, size));
    CHECK_EQ(w->reserve(last, kPage, 0, true), last);
    CHECK_EQ(w->reserve(last, kPage, 0, true), 0);
    CHECK(w->commit(last, kPage, kBoth));
    mark(last, 3);
    CHECK(w->hold(pointer(last + kPage - 8), 8, [] {}) && marked(last, 3));
    CHECK(!w->commit(last, 2 * kPage, kRead) && !w->decommit(last, 2 * kPage) && host_access(last) == Access::ReadWrite);
    CHECK_EQ(w->reserve(0, size, 0, false), 0);
    CHECK_EQ(w->reserve(0, size + kPage, 0, false), 0);
    CHECK_EQ(w->reserve(0, size - kPage, 0, false), base);
    CHECK_EQ(w->reserve(0, kPage, 0, false), 0);
    w->release(base, size);
    CHECK(w->is_free(base, size) && host_access(last) == Access::None);
    CHECK_EQ(w->reserve(last, 2 * kPage, 0, false), base);              // not from there on, so from the start
    CHECK_EQ(w->reserve(base + kPage, kPage, 0, false), base + 2 * kPage);
    const uint64_t aligned = w->reserve(0, kPage, 2 * kMiB, false);
    CHECK(aligned && aligned % (2 * kMiB) == 0);
    w->release(base + kPage, kPage);                                    // a part of the first one
    CHECK_EQ(w->reserve(0, kPage, 0, false), base + kPage);
    w->release(base, size);
    // beyond the end the host is asked: all of it or nothing
    const uint64_t over = w->reserve(last, 2 * kPage, 0, true);
    CHECK(over == 0 || over == last);
    if (over) {
        CHECK(w->commit(over, 2 * kPage, kBoth));
        for (uint64_t at = over; at < over + 2 * kPage; at += 8) put(at, at);
        CHECK(w->hold(pointer(over), 2 * kPage, [] {}) && get(last + kPage) == last + kPage);
        CHECK(w->map(over, 2 * kPage, 0, kBoth) && w->unmap(over, 2 * kPage));
        w->release(over, 2 * kPage);
    }
    CHECK_EQ(w->reserve(kGpuAddressLimit - kPage, 2 * kPage, 0, true), 0);          // the GPU's descriptors cannot say it
    CHECK_EQ(w->reserve(kGpuAddressLimit, kPage, 0, true), 0);
    CHECK_EQ(w->reserve(0, kPage, 0, true), 0);
    CHECK_EQ(w->reserve(~0ull - kPage + 1, kPage, 0, true), 0);
}
TEST_CASE(end_of_the_window) { ends(true); ends(false); }

// ---------------------------------------------------------------------------------------------------- random calls against a model
static void against_model(bool aliases, uint64_t seed, int rounds) {
    constexpr uint64_t kPages = 80, kPhysical = 48;
    enum Kind { Nothing, Own, Physical };
    struct Page { bool reserved = false; Kind kind = Nothing; uint32_t protection = 0; uint64_t value = 0, physical = 0; };
    auto w = make_window(aliases, 16 * kMiB, 4 * kMiB);
    aliases = w->space().aliases;
    const uint64_t middle = (w->space().base + 4 * kMiB) / (2 * kMiB) * (2 * kMiB), base = middle - kPages / 2 * kPage;     // Windows' views end at the middle
    const uint64_t offset = 4 * kMiB - kPhysical * kPage;               // the end of the physical memory
    std::vector<Page> pages(kPages);
    std::vector<uint64_t> physical(kPhysical);
    std::mt19937_64 random(seed);
    uint64_t next = 1;
    int done[9] = {}, refused = 0;
    for (int round = 0; round < rounds; ++round) {
        const uint64_t i = random() % kPages, n = std::min(kPages - i, 1 + random() % (random() % 8 ? 12 : 60)), at = base + i * kPage, bytes = n * kPage;
        const auto first = pages.begin() + ptrdiff_t(i), last = first + ptrdiff_t(n);
        static const uint32_t kinds[] = {kRead, kBoth, kBoth, kBoth, 0, kGpuRead, kGpuRead | kGpuWrite, kCpuRead | kCpuExecute, kCpuWrite};
        const uint32_t protection = kinds[random() % 9];
        const bool reserved = std::all_of(first, last, [](const Page& p) { return p.reserved; });
        const int op = int(random() % 9);
        bool expected = true, got = true;
        switch (op) {
        case 0:
            expected = std::none_of(first, last, [](const Page& p) { return p.reserved; });
            CHECK_EQ(w->is_free(at, bytes), expected);
            got = w->reserve(at, bytes, 0, true) == at;
            if (expected) for (auto p = first; p != last; ++p) p->reserved = true;
            break;
        case 1:
            if (random() % 3) break;                                    // or nothing would ever be reserved
            w->release(at, bytes);
            std::fill(first, last, Page{});
            break;
        case 2:
            expected = reserved;
            got = w->commit(at, bytes, protection);
            if (expected) for (auto p = first; p != last; ++p) { if (p->kind == Nothing) { p->kind = Own; p->value = 0; } p->protection = protection; }
            break;
        case 3:
            expected = std::all_of(first, last, [](const Page& p) { return p.kind != Nothing; });
            got = w->protect(at, bytes, protection);
            if (expected) for (auto p = first; p != last; ++p) p->protection = protection;
            break;
        case 4:
            got = w->decommit(at, bytes);
            for (auto p = first; p != last; ++p) p->kind = Nothing;
            break;
        case 5: case 6: {
            const uint64_t from = random() % (kPhysical + 2);
            expected = reserved && from + n <= kPhysical;
            if (!aliases) for (const Page& p : pages) if (p.kind == Physical && (&p < &pages[i] || &p >= &pages[i] + n) && p.physical >= from && p.physical < from + n) expected = false;
            got = w->map(at, bytes, offset + from * kPage, protection);
            if (expected) for (uint64_t k = 0; k < n; ++k) { first[ptrdiff_t(k)].kind = Physical; first[ptrdiff_t(k)].physical = from + k; first[ptrdiff_t(k)].protection = protection; }
            break;
        }
        case 7:
            expected = std::all_of(first, last, [](const Page& p) { return p.kind == Physical; });
            got = w->unmap(at, bytes);
            if (expected) for (auto p = first; p != last; ++p) p->kind = Nothing;
            break;
        case 8:
            for (uint64_t k = i; k < i + n; ++k) {
                Page& p = pages[k];
                if (p.kind == Nothing || memory::access_of(p.protection) != Access::ReadWrite) continue;
                mark(base + k * kPage, ++next);
                (p.kind == Physical ? physical[p.physical] : p.value) = next;
            }
            break;
        }
        CHECK_EQ(got, expected);
        ++done[op];
        refused += !expected;

        const auto readable = [](const Page& p) { return p.kind != Nothing && memory::access_of(p.protection) != Access::None; };
        for (uint64_t k = 0; k < kPages; ++k) {
            const Page& p = pages[k];
            const Access access = p.kind == Nothing ? Access::None : memory::access_of(p.protection);
            const Access real = host_access(base + k * kPage);
            CHECK(real == access);
            if (real != Access::None && readable(p)) CHECK(marked(base + k * kPage, p.kind == Physical ? physical[p.physical] : p.value));
        }
        bool read = false;
        const uint64_t j = random() % kPages, m = std::min(kPages - j, 1 + random() % 6);
        const bool can = std::all_of(pages.begin() + ptrdiff_t(j), pages.begin() + ptrdiff_t(j + m), readable);
        CHECK_EQ(w->hold(pointer(base + j * kPage + random() % 100), m * kPage - 100, [&] { read = true; }), can);
        CHECK_EQ(read, can);
        if (nue_test::failures() > 20) { std::printf("  round %d, operation %d on %llu pages from %llu\n", round, op, (unsigned long long)n, (unsigned long long)i); return; }
    }
    std::printf("  aliases %d: reserved %d, released %d, committed %d, protected %d, decommitted %d, mapped %d, unmapped %d, written %d times; %d calls refused, as they should be\n",
                aliases, done[0], done[1], done[2], done[3], done[4], done[5] + done[6], done[7], done[8], refused);
}
TEST_CASE(random_calls) {
    for (uint64_t seed = 1; seed <= 3 && nue_test::failures() < 20; ++seed) { against_model(true, seed, 1500); against_model(false, seed, 1500); }
}

// ---------------------------------------------------------------------------------------------------- readers from outside
static void waiting(bool aliases) {
    auto w = make_window(aliases);
    const uint64_t a = w->reserve(0, 64 * kPage, 2 * kMiB, false), b = a + 32 * kPage;
    CHECK(w->commit(a, 16 * kPage, kBoth) && w->map(b, 16 * kPage, 0, kBoth));
    mark(a, 1);
    for (int i = 0; i < 16; ++i) mark(b + i * kPage, 300 + i);
    // only a call that takes away these very bytes waits: all of this ends while they are being read
    std::atomic<int> good{0};
    CHECK(w->hold(pointer(a), 2 * kPage, [&] {
        std::thread([&] {
            good += w->decommit(a + 2 * kPage, kPage);
            good += w->commit(a + 2 * kPage, kPage, kBoth);
            good += w->protect(a + 3 * kPage, kPage, 0);
            good += w->protect(a, kPage, kRead);                        // it can be read still
            good += w->map(b + 16 * kPage, kPage, 20 * kPage, kBoth);
            const uint64_t more = w->reserve(0, kPage, 0, false);
            good += more != 0;
            w->release(more, kPage);
        }).join();
        CHECK(marked(a, 1));
    }));
    CHECK_EQ(good.load(), 6);
    good = 0;
    CHECK(w->hold(pointer(b), kPage, [&] {                              // and so does this, next to them in one mapping; on Windows they are gone for a moment, and nobody sees it
        std::thread([&] { good += w->unmap(b + 4 * kPage, 4 * kPage); good += w->map(b + 5 * kPage, kPage, 30 * kPage, kBoth); }).join();
        CHECK(marked(b, 300));
    }));
    CHECK(good == 2 && marked(b + 3 * kPage, 303) && marked(b + 8 * kPage, 308));

    // one that does take them away
    std::atomic<int> stage{0}, answer{0};
    std::thread taker, asker;
    CHECK(w->hold(pointer(b), 1, [&] {
        taker = std::thread([&] { stage = 1; good = w->unmap(b, 2 * kPage); stage = 2; });
        CHECK(soon([&] { return !w->hold(pointer(b), 1, [] {}); }));    // from inside a hold: no, as soon as somebody waits to take it
        asker = std::thread([&] { answer = w->hold(pointer(b + kPage), 1, [] {}) ? 1 : 2; });          // from outside: when it is decided
        CHECK(w->hold(pointer(b + 2 * kPage), 1, [] {}));
        std::thread([&] { CHECK(w->commit(a + 20 * kPage, kPage, kBoth)); }).join();        // the others go on
        nap(20);
        CHECK(stage == 1 && answer == 0 && marked(b, 300));
    }));
    taker.join();
    asker.join();
    CHECK(stage == 2 && good == 1 && answer == 2 && host_access(b) == Access::None);

    // something else is put in its place: whoever asks in between gets that
    uint64_t seen = 0;
    CHECK(w->hold(pointer(b + 8 * kPage), 1, [&] {
        taker = std::thread([&] { good = w->map(b + 8 * kPage, kPage, 0, kRead); });
        CHECK(soon([&] { return !w->hold(pointer(b + 8 * kPage), 1, [] {}); }));
        asker = std::thread([&] { w->hold(pointer(b + 8 * kPage), 1, [&] { seen = get(b + 8 * kPage); }); });
        nap(20);
        CHECK(marked(b + 8 * kPage, 308));
    }));
    taker.join();
    asker.join();
    CHECK(good == 1 && seen == 300);

    // from inside a hold of the same bytes it would wait for itself
    nue::legacy::x64::set_fatal_handler([](const char* text) { throw std::runtime_error(text); });
    std::string said;
    try { w->hold(pointer(a), 1, [&] { w->decommit(a, kPage); }); } catch (const std::exception& e) { said = e.what(); }
    nue::legacy::x64::set_fatal_handler(nullptr);
    CHECK(said.find("taken away") != std::string::npos);
    CHECK(w->hold(pointer(a), 1, [&] { CHECK(marked(a, 1)); }) && w->decommit(a, kPage));

    // more of them at once than there are places at first, the one that counts in the innermost
    stage = 0;
    const std::function<void(int)> deeper = [&](int n) {
        if (n) { CHECK(w->hold(pointer(a + (n > 1 ? 4 : 5) * kPage), 1, [&] { deeper(n - 1); })); return; }
        taker = std::thread([&] { stage = 1; w->decommit(a + 5 * kPage, kPage); stage = 2; });
        CHECK(soon([&] { return !w->hold(pointer(a + 5 * kPage), 1, [] {}); }));
        nap(20);
        CHECK(stage == 1 && marked(a + 5 * kPage, 0));
    };
    deeper(150);
    taker.join();
    CHECK(stage == 2 && !w->hold(pointer(a + 5 * kPage), 1, [] {}) && w->hold(pointer(a + 4 * kPage), 1, [] {}));
}
TEST_CASE(who_waits) { waiting(true); waiting(false); }

// A title's own threads use memory whose neighbours in the same mapping go and come, and that is mapped over with the same bytes. They hold nothing.
TEST_CASE(neighbours_stay) {
    auto w = make_window(true);
    if (!w->space().aliases) return;
    const uint64_t a = w->reserve(0, 128 * kPage, 2 * kMiB, false), size = 128 * kPage;
    CHECK(w->map(a, size, 0, kBoth));
    for (int i = 0; i < 128; ++i) mark(a + i * kPage, 500 + i);
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> wrong{0}, reads{0}, writes{0}, holds{0};
    std::thread reader([&] {
        for (uint64_t n = 0; !stop; ++n) { const uint64_t i = n % 2 ? n / 2 % 8 : 120 + n / 2 % 8; wrong += !marked(a + i * kPage, 500 + i); ++reads; }
    });
    std::thread writer([&] { for (uint64_t n = 1; !stop; ++n) { put(a + 16 * kPage + 64, n); wrong += get(a + 16 * kPage + 64) != n; writes = n; } });
    std::thread holder([&] {
        while (!stop) w->hold(pointer(a), 4 * kPage, [&] { for (int i = 0; i < 4; ++i) wrong += !marked(a + i * kPage, 500 + i); ++holds; });
    });
    CHECK(soon([&] { return reads && writes && holds; }));
    int refused = 0;
    for (int round = 0; round < 300; ++round) {
        refused += !w->unmap(a + 40 * kPage, 8 * kPage);
        refused += !w->map(a + 42 * kPage, 2 * kPage, 42 * kPage, kRead);
        refused += !w->unmap(a + 100 * kPage, kPage);
        refused += !w->map(a, size, 0, kBoth);
    }
    stop = true;
    reader.join();
    writer.join();
    holder.join();
    std::printf("  %llu reads, %llu writes and %llu holds during 1200 changes\n", (unsigned long long)reads, (unsigned long long)writes, (unsigned long long)holds);
    CHECK(wrong == 0 && refused == 0 && get(a + 16 * kPage + 64) == writes);
    for (int i = 0; i < 128; ++i) CHECK(marked(a + i * kPage, 500 + i));
}

static void many_threads(bool aliases) {
    auto w = make_window(aliases);
    aliases = w->space().aliases;
    constexpr uint64_t kHalf = 32;
    const uint64_t a = w->reserve(0, 2 * kHalf * kPage, 2 * kMiB, false);
    CHECK(w->map(a, 2 * kHalf * kPage, 0, kBoth));
    for (uint64_t i = 0; i < 2 * kHalf; ++i) mark(a + i * kPage, 700 + i);
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> wrong{0}, held{0}, refused{0};
    std::vector<std::thread> takers, holders;
    for (uint64_t t = 0; t < 2; ++t) takers.emplace_back([&, t] {       // each has a half of the addresses and of the physical memory
        std::mt19937_64 random(t + 10);
        for (int round = 0; round < 2500; ++round) {
            const uint64_t i = random() % kHalf, n = std::min(kHalf - i, 1 + random() % 8), from = random() % (kHalf - n + 1), at = a + (t * kHalf + i) * kPage;
            switch (random() % 4) {
            case 0: case 1: refused += !w->map(at, n * kPage, (t * kHalf + from) * kPage, random() % 2 ? kBoth : kRead) && aliases; break;
            case 2: refused += !w->decommit(at, n * kPage); break;
            case 3: if (w->protect(at, n * kPage, 0)) refused += !w->protect(at, n * kPage, kRead); break;
            }
        }
    });
    for (uint64_t t = 0; t < 3; ++t) holders.emplace_back([&, t] {
        std::mt19937_64 random(t + 20);
        while (!stop) {
            const uint64_t i = random() % (2 * kHalf), n = std::min(2 * kHalf - i, 1 + random() % 5), at = a + i * kPage;
            held += w->hold(pointer(at), n * kPage, [&] {               // whatever it is, it is whole, and it stays
                uint64_t before[5];
                for (uint64_t k = 0; k < n; ++k) {
                    before[k] = get(at + k * kPage);
                    wrong += before[k] < 700 || before[k] >= 700 + 2 * kHalf || get(at + (k + 1) * kPage - 8) != before[k];
                }
                if (random() % 4 == 0) std::this_thread::yield();
                const uint64_t j = random() % (2 * kHalf);
                w->hold(pointer(a + j * kPage), 8, [&] { wrong += get(a + j * kPage) < 700; });
                for (uint64_t k = 0; k < n; ++k) wrong += get(at + k * kPage) != before[k];
            });
        }
    });
    for (std::thread& t : takers) t.join();
    CHECK(w->map(a, 2 * kHalf * kPage, 0, kRead));
    const uint64_t during = held;
    CHECK(soon([&] { return held > during; }));
    stop = true;
    for (std::thread& t : holders) t.join();
    std::printf("  aliases %d: %llu holds during 5000 changes\n", aliases, (unsigned long long)during);
    CHECK(wrong == 0 && refused == 0);
    for (uint64_t i = 0; i < 2 * kHalf; ++i) CHECK(marked(a + i * kPage, 700 + i));
}
TEST_CASE(readers_and_takers) { many_threads(true); many_threads(false); }

TEST_CASE(cost_of_a_hold) {                                             // said, not checked: machines differ
    auto w = make_window(true);
    const uint64_t a = w->reserve(0, 512 * kPage, 0, false);
    CHECK(w->commit(a, 512 * kPage, kBoth));
    for (const uint64_t n : {1, 16, 512}) {
        uint64_t sum = 0;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 200000; ++i) w->hold(pointer(a), n * kPage, [&] { sum += uint64_t(i); });
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / 200000;
        std::printf("  %llu KiB: %.0f ns\n", (unsigned long long)(n * kPage >> 10), ns);
        CHECK_EQ(sum, 200000ull * 199999 / 2);
    }
}

TEST_MAIN_BEGIN
    RUN(refusals);
    RUN(small_address_spaces);
    RUN(ranges);
    RUN(this_host);
    RUN(views);
    RUN(content_stays);
    RUN(end_of_the_window);
    RUN(random_calls);
    RUN(who_waits);
    RUN(neighbours_stay);
    RUN(readers_and_takers);
    RUN(cost_of_a_hold);
TEST_MAIN_END
