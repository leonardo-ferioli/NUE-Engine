// The console's memory functions, called as a title does. Addresses are never the test's own idea: a host may have something anywhere, so a fixed mapping goes inside a range that
// was reserved first. Every case gives back what it took, and says so at its end.
//
// The window is made once in a process. So the program starts itself again for what depends on it: "one-address" does everything on a window that shows memory at one address only,
// as some hosts have to, and "neo" looks at the model of the console with more memory.
#include "nue_test.h"
#include "support/guest.hpp"
#include "support/image_writer.hpp"

#include "memory/memory.hpp"
#include "memory/types.hpp"
#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/system/system.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

using namespace nue::legacy::ps4;
using namespace nue::legacy::ps4::system::memory;                       // the numbers and the structures; what they are is checked against bytes in `layouts`
using system::RangeInfo;
using system::RangeKind;

namespace {

constexpr uint64_t P = 0x4000;
void* const none = nullptr;                                            // with a type: a nullptr_t has no bytes that could go into a register
constexpr int kFixed = 0x10, kNoOverwrite = 0x80, kNoCoalesce = 0x400000;

template <class R = int32_t, class... A> R k(const char* name, A... arguments) { return guest::import<R>("libkernel", name, arguments...); }
template <class... A> bool fails(int32_t error, const char* name, A... arguments) {
    const int32_t got = k(name, arguments...);
    if (got != kernel_error(error)) std::printf("  %s answers %08x, not %08x\n", name, unsigned(got), unsigned(kernel_error(error)));
    return got == kernel_error(error);
}
volatile uint64_t& word(uint64_t address) { return *reinterpret_cast<volatile uint64_t*>(static_cast<uintptr_t>(address)); }

int64_t allocate(uint64_t bytes, int type = 0) {
    int64_t at = -1;
    CHECK_EQ(k("sceKernelAllocateMainDirectMemory", bytes, 0, type, &at), 0);
    return at;
}
uint64_t reserve(uint64_t bytes) {
    uint64_t at = 0;
    CHECK_EQ(k("sceKernelReserveVirtualRange", &at, bytes, 0, 0), 0);
    return at;
}
uint64_t available() {
    uint64_t bytes = 0;
    CHECK_EQ(k("sceKernelAvailableFlexibleMemorySize", &bytes), 0);
    return bytes;
}
VirtualQueryInfo query(uint64_t address, int flags = 0) {
    VirtualQueryInfo i{};
    if (const int32_t e = k("sceKernelVirtualQuery", address, flags, &i, sizeof i)) i.start = i.end = uint64_t(uint32_t(e));
    return i;
}
bool shows(uint64_t address, uint64_t start, uint64_t end, int protection, int bits, uint64_t offset = 0, const char* name = "anon", int type = 0) {
    const VirtualQueryInfo i = query(address);
    const bool same = i.start == start && i.end == end && i.protection == protection && i.bits == bits && i.offset == offset && i.memory_type == type && !std::strcmp(i.name, name);
    if (!same) std::printf("  at %llx: %llx-%llx protection %x bits %x offset %llx type %d \"%s\"\n", ull(address), ull(i.start), ull(i.end), unsigned(i.protection), i.bits, ull(i.offset), i.memory_type, i.name);
    return same;
}
bool nothing_at(uint64_t address) { return fails(kEACCES, "sceKernelVirtualQuery", address, 0, std::vector<VirtualQueryInfo>(1).data(), sizeof(VirtualQueryInfo)); }
bool all_given_back() {
    DirectQueryInfo d{};
    return available() == 448 * kMiB && k("sceKernelDirectMemoryQuery", 0, 1, &d, sizeof d) == kernel_error(kEACCES);
}

}  // namespace

TEST_CASE(layouts) {                                                    // as a title's compiler laid them out
    uint64_t at = 0;
    CHECK_EQ(k("sceKernelMapNamedFlexibleMemory", &at, 2 * P, 0x33, 0, "a name"), 0);
    uint8_t raw[72 + 8];
    std::memset(raw, 0xEE, sizeof raw);
    CHECK_EQ(k("sceKernelVirtualQuery", at + P + 5, 0, raw, 72), 0);
    uint64_t start, end, offset;
    uint32_t protection, type;
    std::memcpy(&start, raw, 8), std::memcpy(&end, raw + 8, 8), std::memcpy(&offset, raw + 16, 8), std::memcpy(&protection, raw + 24, 4), std::memcpy(&type, raw + 28, 4);
    CHECK(start == at && end == at + 2 * P && offset == 0 && protection == 0x33 && type == 0 && raw[32] == 0x11 && raw[72] == 0xEE);
    CHECK_STR(reinterpret_cast<const char*>(raw) + 33, "a name");
    CHECK_EQ(k("sceKernelMunmap", at, 2 * P), 0);
    CHECK(fails(kEINVAL, "sceKernelVirtualQuery", at, 0, raw, 71));
    CHECK(all_given_back());
}

TEST_CASE(direct_memory) {
    const uint64_t size = k<uint64_t>("sceKernelGetDirectMemorySize");
    CHECK_EQ(size, (5248 - 448 - 64) * kMiB);
    int64_t a = -1, b = -1, c = -1, start = 0, end = 0;
    CHECK_EQ(k("sceKernelAllocateDirectMemory", 0, size, 4 * P, 0, 0, &a), 0);
    CHECK_EQ(k("sceKernelAllocateDirectMemory", 0, size, 2 * P, 2 * kMiB, 3, &b), 0);
    CHECK_EQ(k("sceKernelAllocateDirectMemory", 0, size, P, 0, 0, &c), 0);
    CHECK(a == 0 && b == int64_t(2 * kMiB) && c == int64_t(4 * P));     // the lowest place that fits
    DirectQueryInfo i{};
    CHECK_EQ(k("sceKernelDirectMemoryQuery", 3 * P + 7, 0, &i, sizeof i), 0);
    CHECK(i.start == 0 && i.end == 5 * P && i.memory_type == 0);        // two of one type, side by side, are one
    CHECK(fails(kEACCES, "sceKernelDirectMemoryQuery", 5 * P, 0, &i, sizeof i));
    CHECK_EQ(k("sceKernelDirectMemoryQuery", 5 * P, 1, &i, sizeof i), 0);
    CHECK(i.start == 2 * kMiB && i.end == 2 * kMiB + 2 * P && i.memory_type == 3);
    int32_t type = -1;
    CHECK_EQ(k("sceKernelGetDirectMemoryType", b + int64_t(P), &type, &start, &end), 0);
    CHECK(type == 3 && start == b && end == b + int64_t(2 * P));
    CHECK(fails(kENOENT, "sceKernelGetDirectMemoryType", 5 * P, &type, &start, &end));

    uint64_t room = 0;
    CHECK_EQ(k("sceKernelAvailableDirectMemorySize", 0, 2 * kMiB, 0, &start, &room), 0);
    CHECK(start == int64_t(5 * P) && room == 2 * kMiB - 5 * P);
    CHECK_EQ(k("sceKernelAvailableDirectMemorySize", 0, size, kMiB, &start, &room), 0);
    CHECK(start == int64_t(3 * kMiB) && room == size - 3 * kMiB);
    CHECK_EQ(k("sceKernelAvailableDirectMemorySize", 0, size, 0, none, none), 0);
    CHECK(fails(kENOMEM, "sceKernelAvailableDirectMemorySize", 0, 5 * P, 0, &start, &room));
    CHECK(fails(kEINVAL, "sceKernelAvailableDirectMemorySize", 0, size, 3 * P, &start, &room));

    CHECK_EQ(k("sceKernelSetDirectMemoryType", P, P, 3), 0);
    CHECK_EQ(k("sceKernelDirectMemoryQuery", 0, 0, &i, sizeof i), 0);
    CHECK(i.end == P && i.memory_type == 0);
    CHECK_EQ(k("sceKernelReleaseDirectMemory", 2 * P, P), 0);           // out of the middle
    CHECK_EQ(k("sceKernelDirectMemoryQuery", 2 * P, 1, &i, sizeof i), 0);
    CHECK(i.start == 3 * P && i.end == 5 * P);
    CHECK(fails(kENOENT, "sceKernelCheckedReleaseDirectMemory", 0, 5 * P));                         // has a hole, and nothing of it goes
    CHECK_EQ(k("sceKernelDirectMemoryQuery", 0, 0, &i, sizeof i), 0);
    CHECK_EQ(k("sceKernelCheckedReleaseDirectMemory", b, 2 * P), 0);
    CHECK_EQ(k("sceKernelReleaseDirectMemory", 0, 16 * P), 0);          // the rest, and what is nobody's
    CHECK(all_given_back());

    for (const auto& [from, to, bytes, alignment, kind, error] : std::initializer_list<std::tuple<int64_t, uint64_t, uint64_t, uint64_t, int, int>>{
             {-1, size, P, 0, 0, kEINVAL}, {0, size, 0, 0, 0, kEINVAL}, {0, size, P + 1, 0, 0, kEINVAL}, {0, size, P, 3 * P, 0, kEINVAL}, {0, size, P, 0x2000, 0, kEINVAL}, {0, size, P, 0, 11, kEINVAL},
             {0, size, P, 0, -1, kEINVAL}, {0, size, size + P, 0, 0, kEAGAIN}, {int64_t(P), P, P, 0, 0, kEAGAIN}, {int64_t(P), 2 * P, 2 * P, 0, 0, kEAGAIN}, {int64_t(size), size + P, P, 0, 0, kEAGAIN}})
        CHECK(fails(error, "sceKernelAllocateDirectMemory", from, to, bytes, alignment, kind, &a));
    CHECK(fails(kEINVAL, "sceKernelReleaseDirectMemory", 5, P) && fails(kEINVAL, "sceKernelReleaseDirectMemory", 0, 5) && fails(kEINVAL, "sceKernelReleaseDirectMemory", -int64_t(P), P));
    CHECK_EQ(k("sceKernelReleaseDirectMemory", 0, 0), 0);
    CHECK(fails(kEINVAL, "sceKernelDirectMemoryQuery", 0, 0, &i, 23) && fails(kEINVAL, "sceKernelDirectMemoryQuery", -1, 0, &i, 24) && fails(kEINVAL, "sceKernelGetDirectMemoryType", -1, &type, &start, &end));
}

TEST_CASE(direct_mappings) {
    const int64_t memory = allocate(8 * P);
    uint64_t at = 0, again = 0;
    CHECK_EQ(k("sceKernelMapDirectMemory", &at, 8 * P, 0x33, 0, memory, 64 * P), 0);
    CHECK(at && at % (64 * P) == 0 && at + 8 * P <= kUserAreaEnd);
    CHECK(shows(at + 3 * P, at, at + 8 * P, 0x33, kIsDirect | kIsCommitted, uint64_t(memory)));
    for (uint64_t i = 0; i < 8; ++i) word(at + i * P) = 100 + i;

    // the same memory a second time
    const int32_t second = k("sceKernelMapNamedDirectMemory", &again, 2 * P, 1, 0, memory + int64_t(P), 0, "again");
    if (space().aliases) {
        CHECK_EQ(second, 0);
        CHECK(word(again) == 101 && word(again + P) == 102);
        word(at + P) = 7;
        CHECK_EQ(word(again), 7);
        CHECK(shows(again, again, again + 2 * P, 1, kIsDirect | kIsCommitted, uint64_t(memory) + P, "again"));
        CHECK(fails(kEBUSY, "sceKernelMtypeprotect", at, 2 * P, 3, 0x33));                          // one memory cannot be of two types
        CHECK_EQ(k("sceKernelMunmap", again, 2 * P), 0);
        word(at + P) = 101;
    } else CHECK_EQ(second, kernel_error(kEBUSY));

    // a change in the middle makes three of one, and its end one of three
    CHECK_EQ(k("sceKernelMprotect", at + 2 * P + 100, P, 0x10), 0);     // touches two pages
    CHECK(shows(at, at, at + 2 * P, 0x33, 18, uint64_t(memory)) && shows(at + 2 * P, at + 2 * P, at + 4 * P, 0x10, 18, uint64_t(memory) + 2 * P));
    CHECK(shows(at + 4 * P, at + 4 * P, at + 8 * P, 0x33, 18, uint64_t(memory) + 4 * P));
    CHECK_EQ(word(at + 2 * P), 102);                                    // the GPU's right to read is the host's
    CHECK_EQ(k("sceKernelMprotect", at + 2 * P, 2 * P, 0x32), 0);       // whoever may write may read
    CHECK(shows(at, at, at + 8 * P, 0x33, 18, uint64_t(memory)));

    // its type, and memory that nobody may write
    CHECK_EQ(k("sceKernelMtypeprotect", at + 6 * P, 2 * P, 10, 0x11), 0);
    CHECK(shows(at + 7 * P, at + 6 * P, at + 8 * P, 0x11, 18, uint64_t(memory) + 6 * P, "anon", 10));
    CHECK(fails(kEACCES, "sceKernelMprotect", at + 5 * P, 2 * P, 3) && fails(kEACCES, "sceKernelMtypeprotect", at, P, 10, 3) && fails(kEACCES, "sceKernelMtypeprotect", at, P, 0, 5));
    CHECK(fails(kEINVAL, "sceKernelMtypeprotect", at, P, 11, 1) && fails(kEINVAL, "sceKernelMtypeprotect", at, P, 0, 8));
    CHECK(shows(at, at, at + 6 * P, 0x33, 18, uint64_t(memory)));       // nothing of those that failed is left
    again = 0;
    CHECK_EQ(k("sceKernelMunmap", at + 6 * P, 2 * P), 0);
    CHECK(fails(kEACCES, "sceKernelMapDirectMemory", &again, P, 3, 0, memory + int64_t(6 * P), 0) && fails(kEACCES, "sceKernelMapDirectMemory2", &again, P, 10, 0x20, 0, memory + int64_t(6 * P), 0));
    CHECK_EQ(k("sceKernelMapDirectMemory2", &again, 2 * P, 3, 0x33, 0, memory + int64_t(6 * P), 0), 0);
    CHECK(shows(again, again, again + 2 * P, 0x33, 18, uint64_t(memory) + 6 * P, "anon", 3));
    CHECK(word(again) == 106 && word(again + P) == 107);                // it kept what it held
    CHECK_EQ(k("sceKernelMunmap", again, 2 * P), 0);

    // memory of several types behind one mapping is told apart
    CHECK_EQ(k("sceKernelMunmap", at, 6 * P), 0);
    CHECK_EQ(k("sceKernelMapDirectMemory", &at, 8 * P, 3, 0, memory, 0), 0);
    CHECK(shows(at + P, at, at + 6 * P, 3, 18, uint64_t(memory)) && shows(at + 6 * P, at + 6 * P, at + 8 * P, 3, 18, uint64_t(memory) + 6 * P, "anon", 3));
    uint64_t start = 0, end = 0;
    uint32_t protection = 0;
    CHECK_EQ(k("sceKernelQueryMemoryProtection", at + P, &start, &end, &protection), 0);
    CHECK(start == at && end == at + 8 * P && protection == 3);         // here not

    // memory given back takes its mappings along
    CHECK_EQ(k("sceKernelReleaseDirectMemory", memory + int64_t(2 * P), P), 0);
    CHECK(nothing_at(at + 2 * P) && shows(at, at, at + 2 * P, 3, 18, uint64_t(memory)) && query(at + 3 * P).start == at + 3 * P);
    again = 0;
    CHECK(fails(kEACCES, "sceKernelMapDirectMemory", &again, 2 * P, 3, 0, memory + int64_t(P), 0));  // not all of it is the title's
    CHECK_EQ(again, 0);

    for (const auto& [bytes, kind, prot, flags, physical, alignment] : std::initializer_list<std::tuple<uint64_t, int, int, int, int64_t, uint64_t>>{
             {0, -1, 3, 0, 0, 0}, {P + 1, -1, 3, 0, 0, 0}, {P, -1, 3, 0, 1, 0}, {P, -1, 3, 0, 0, 3 * P}, {P, -1, 3, 0, 0, 0x1000}, {P, -1, 3, 0, 0, 1ull << 31}, {P, -1, 7, 0, 0, 0}, {P, -1, 0x103, 0, 0, 0},
             {P, 11, 3, 0, 0, 0}, {P, -2, 3, 0, 0, 0}, {P, -1, 3, 0x1000, 0, 0}, {P, -1, 3, 0x200000, 0, 0}, {P, -1, 3, kFixed, 0, 0}, {P, -1, 3, 0, 0x5000000000, 0}, {P, -1, 3, 0, -int64_t(P), 0}}) {
        uint64_t zero = 0;
        CHECK(fails(kEINVAL, "sceKernelMapDirectMemory2", &zero, bytes, kind, prot, flags, physical, alignment));
    }
    uint64_t odd = at + 1, high = kUserAreaEnd - P;
    CHECK(fails(kEINVAL, "sceKernelMapDirectMemory", &odd, P, 3, 0, memory, 0) && fails(kEINVAL, "sceKernelMapDirectMemory", &high, 2 * P, 3, kFixed, memory, 0));
    again = 0;
    CHECK(fails(space().aliases ? kEFAULT : kEBUSY, "sceKernelMapNamedDirectMemory", &again, P, 3, 0, memory + int64_t(3 * P), 0, none));         // and yet it is mapped, if it can be a second time
    if (space().aliases) CHECK(again != 0 && k("sceKernelMunmap", again, P) == 0);
    CHECK_EQ(k("sceKernelReleaseDirectMemory", memory, 8 * P), 0);
    CHECK(nothing_at(at) && nothing_at(at + 7 * P) && range_is_free(at, 8 * P));
    CHECK(all_given_back());
}

TEST_CASE(flexible_memory) {
    uint64_t at = 0, other = 0, size = 0;
    CHECK_EQ(k("sceKernelConfiguredFlexibleMemorySize", &size), 0);
    CHECK_EQ(size, 448 * kMiB);
    CHECK_EQ(k("sceKernelMapNamedFlexibleMemory", &at, 6 * P, 2, 0, "mine"), 0);
    CHECK_EQ(available(), size - 6 * P);
    CHECK(shows(at, at, at + 6 * P, 3, kIsFlexible | kIsCommitted, 0, "mine"));
    for (uint64_t i = 0; i < 6; ++i) { CHECK_EQ(word(at + i * P + P - 8), 0); word(at + i * P + P - 8) = 50 + i; }
    CHECK_EQ(k("sceKernelMunmap", at + 2 * P, P), 0);
    CHECK(available() == size - 5 * P && nothing_at(at + 2 * P) && word(at + 2 * P - 8) == 51 && word(at + 4 * P - 8) == 53);
    CHECK(shows(at + 3 * P, at + 3 * P, at + 6 * P, 3, 17, 0, "mine"));

    CHECK_EQ(k("sceKernelReleaseFlexibleMemory", at + 3 * P, P), 0);    // forgets, and stays
    CHECK(word(at + 4 * P - 8) == 0 && word(at + 5 * P - 8) == 54 && shows(at + 3 * P, at + 3 * P, at + 6 * P, 3, 17, 0, "mine"));
    CHECK(fails(kEINVAL, "sceKernelReleaseFlexibleMemory", 0, P) && fails(kEINVAL, "sceKernelReleaseFlexibleMemory", at, 0) && fails(kEINVAL, "sceKernelReleaseFlexibleMemory", at + 8, P));

    // over it at a fixed address: new pages, and the budget counts them once
    other = at + 4 * P;
    CHECK(fails(kENOMEM, "sceKernelMapFlexibleMemory", &other, P, 3, kFixed | kNoOverwrite));
    CHECK_EQ(k("sceKernelMapFlexibleMemory", &other, P, 1, kFixed), 0);
    CHECK(other == at + 4 * P && word(at + 5 * P - 8) == 0 && word(at + 6 * P - 8) == 55 && available() == size - 5 * P);
    CHECK(shows(other, other, other + P, 1, 17) && shows(at + 5 * P, at + 5 * P, at + 6 * P, 3, 17, 0, "mine"));
    CHECK_EQ(k("sceKernelMprotect", other, P, 3), 0);
    CHECK_EQ(k("sceKernelSetVirtualRangeName", other, P, "mine"), 0);
    CHECK(shows(other, other, other + P, 3, 17, 0, "mine"));            // equal to its neighbours, and another mapping all the same

    uint64_t too_much = 0;
    CHECK(fails(kENOMEM, "sceKernelMapFlexibleMemory", &too_much, size - 4 * P, 3, 0) && too_much == 0 && available() == size - 5 * P);
    CHECK_EQ(k("sceKernelMapNamedSystemFlexibleMemory", &too_much, P, 3, 0, "system"), 0);         // not the title's
    CHECK(available() == size - 5 * P && k("sceKernelMunmap", too_much, P) == 0 && available() == size - 5 * P);
    CHECK_EQ(k("sceKernelMunmap", at, 6 * P), 0);                       // over the hole

    for (const auto& [bytes, prot, flags] : std::initializer_list<std::tuple<uint64_t, int, int>>{{0, 3, 0}, {P - 1, 3, 0}, {P, 8, 0}, {P, 3, 0x1000}, {P, 3, 0x400}, {P, 3, kFixed}})
        CHECK((other = 0, fails(kEINVAL, "sceKernelMapFlexibleMemory", &other, bytes, prot, flags)));
    other = at + 8;
    CHECK(fails(kEINVAL, "sceKernelMapFlexibleMemory", &other, P, 3, kFixed));
    CHECK_EQ(k("sceKernelMapFlexibleMemory", &other, P, 3, 0), 0);      // a wish is rounded up
    CHECK(other % P == 0 && k("sceKernelMunmap", other, P) == 0);
    other = 0;
    const std::string name31(31, 'n'), name32(32, 'n');
    CHECK(fails(kEFAULT, "sceKernelMapNamedFlexibleMemory", &other, P, 3, 0, none) && fails(kENAMETOOLONG, "sceKernelMapNamedFlexibleMemory", &other, P, 3, 0, name32.c_str()));
    CHECK_EQ(k("sceKernelMapNamedFlexibleMemory", &other, P, 0, 0, name31.c_str()), 0);
    CHECK(shows(other, other, other + P, 0, 17, 0, name31.c_str()) && k("sceKernelMunmap", other, P) == 0);
    CHECK(all_given_back());
}

TEST_CASE(address_space) {
    const uint64_t at = reserve(16 * P);
    CHECK(shows(at + P, at, at + 16 * P, 0, 0) && available() == 448 * kMiB);
    CHECK_EQ(k("sceKernelMprotect", at, P, 3), 0);                      // nothing is there, and nobody says so
    CHECK(shows(at, at, at + 16 * P, 0, 0));
    uint64_t inside = at + 4 * P;
    CHECK_EQ(k("sceKernelMapFlexibleMemory", &inside, 2 * P, 3, kFixed), 0);
    word(inside) = 1;
    CHECK(shows(at, at, at + 4 * P, 0, 0) && shows(at + 6 * P, at + 6 * P, at + 16 * P, 0, 0));
    CHECK_EQ(k("sceKernelReserveVirtualRange", &inside, 2 * P, kFixed, 0), 0);                     // empties it again: reservations are all alike
    CHECK(shows(at, at, at + 16 * P, 0, 0) && available() == 448 * kMiB);
    CHECK_EQ(k("sceKernelReserveVirtualRange", &inside, 2 * P, kFixed | kNoCoalesce, 0), 0);
    CHECK(shows(inside, inside, inside + 2 * P, 0, 0) && shows(at, at, at + 4 * P, 0, 0));          // unless one asks not to be joined
    CHECK_EQ(k("sceKernelSetVirtualRangeName", at + P, P, "named"), 0);
    CHECK(shows(at + P, at + P, at + 2 * P, 0, 0, 0, "named") && k("sceKernelClearVirtualRangeName", at + P, P) == 0 && shows(at + P, at + P, at + 2 * P, 0, 0, 0, ""));
    CHECK(fails(kEFAULT, "sceKernelSetVirtualRangeName", at, P, none));

    VirtualQueryInfo i{};
    CHECK_EQ(k("sceKernelMunmap", at, 4 * P), 0);
    CHECK_EQ(k("sceKernelVirtualQuery", at + P, 1, &i, sizeof i), 0);
    CHECK(i.start == inside && nothing_at(at + P) && fails(kEACCES, "sceKernelVirtualQuery", ~0ull - P, 1, &i, sizeof i));
    CHECK(fails(kEACCES, "sceKernelQueryMemoryProtection", at, none, none, none) && fails(kEACCES, "sceKernelIsStack", at, none, none));
    CHECK_EQ(k("sceKernelMunmap", at + 100, 16 * P - 100), 0);
    CHECK(fails(kEINVAL, "sceKernelMunmap", at, 0) && k("sceKernelMunmap", at, P) == 0);            // nothing there is no error, and nothing to do is one

    for (const auto& [bytes, flags, alignment] : std::initializer_list<std::tuple<uint64_t, int, uint64_t>>{{0, 0, 0}, {5, 0, 0}, {P, 0x1000, 0}, {P, 0, 5}, {P, 0, 1ull << 31}, {P, kFixed, 0}})
        CHECK((inside = 0, fails(kEINVAL, "sceKernelReserveVirtualRange", &inside, bytes, flags, alignment)));

    // stacks: this thread's own, one that the title makes, and one that another part of the layer notes
    uint64_t start = 0, end = 0;
    const Thread& t = current_thread();
    CHECK_EQ(k("sceKernelIsStack", t.stack_high - 64, &start, &end), 0);
    CHECK(start == t.stack_low && end == t.stack_high && (query(start).bits & kIsStack));
    uint64_t noted = reserve_range(0, 4 * P, 0, false);
    CHECK(noted && commit_pages(noted, 4 * P, 3));
    system::note_range(noted, 4 * P, RangeKind::Stack, 3, "a thread");
    CHECK_EQ(k("sceKernelIsStack", noted, &start, &end), 0);
    CHECK(start == noted && end == noted + 4 * P && shows(noted, noted, noted + 4 * P, 3, kIsFlexible | kIsStack | kIsCommitted, 0, "a thread"));
    inside = noted + P;
    CHECK(fails(kENOMEM, "sceKernelMapFlexibleMemory", &inside, P, 3, kFixed) && k("sceKernelMunmap", noted, P) == 0 && query(noted).start == noted);       // it is not the title's to give
    RangeInfo r;
    CHECK(system::find_range(noted + 5, false, r) && r.address == noted && r.bytes == 4 * P && r.kind == RangeKind::Stack && r.protection == 3 && r.name == "a thread");
    system::forget_range(noted, 4 * P);
    CHECK(!system::find_range(noted, false, r) && nothing_at(noted));
    release_range(noted, 4 * P);

    uint64_t aperture = 0, bytes = 0;
    CHECK_EQ(k("sceKernelSetPrtAperture", 2, kUserArea, 64 * P), 0);
    CHECK(k("sceKernelGetPrtAperture", 2, &aperture, &bytes) == 0 && aperture == kUserArea && bytes == 64 * P);
    CHECK(fails(kEINVAL, "sceKernelSetPrtAperture", 3, kUserArea, P) && fails(kEINVAL, "sceKernelSetPrtAperture", 0, kUserArea - P, P) && fails(kEINVAL, "sceKernelGetPrtAperture", -1, &aperture, &bytes));
    CHECK(all_given_back());
}

TEST_CASE(in_batches) {
    const int64_t memory = allocate(4 * P);
    const uint64_t at = reserve(8 * P);
    BatchEntry e[] = {{at, uint64_t(memory), 4 * P, 0x33, 0, 0, BatchOperation::MapDirect}, {at + 4 * P, 0, 2 * P, 3, 0, 0, BatchOperation::MapFlexible}, {at + P, 0, P, 1, 0, 0, BatchOperation::Protect},
                      {at + 2 * P, 0, P, 0x33, 3, 0, BatchOperation::TypeProtect}, {at + 6 * P, 0, 2 * P, 0, 0, 0, BatchOperation::Unmap}, {at, 0, 0, 0, 0, 0, BatchOperation::Unmap}};
    int32_t done = -1;
    CHECK(fails(kEINVAL, "sceKernelBatchMap", e, 6, &done) && done == 5);                          // up to the one without a size
    CHECK(shows(at, at, at + P, 0x33, 18, uint64_t(memory)) && shows(at + P, at + P, at + 2 * P, 1, 18, uint64_t(memory) + P) && shows(at + 5 * P, at + 4 * P, at + 6 * P, 3, 17));
    CHECK(shows(at + 2 * P, at + 2 * P, at + 3 * P, 0x33, 18, uint64_t(memory) + 2 * P, "anon", 3) && nothing_at(at + 6 * P));
    e[0].operation = BatchOperation(5);
    CHECK(fails(kEINVAL, "sceKernelBatchMap", e, 1, none) && fails(kEINVAL, "sceKernelBatchMap", none, 1, &done) && done == 0);
    CHECK_EQ(k("sceKernelMunmap", at, 8 * P), 0);
    BatchEntry anywhere{0, 0, P, 3, 0, 0, BatchOperation::MapFlexible};
    CHECK(k("sceKernelBatchMap2", &anywhere, 1, &done, 0) == 0 && done == 1 && anywhere.address != 0 && k("sceKernelMunmap", anywhere.address, P) == 0);
    CHECK_EQ(k("sceKernelReleaseDirectMemory", memory, 4 * P), 0);
    CHECK(all_given_back());
}

// ---------------------------------------------------------------------------------------------------- mmap, with a file system of one file
namespace {
std::vector<uint8_t> g_file;
int g_open = 0;
bool known(int32_t d) { return d >= 5 && d <= 8; }                      // 5 for reading, 6 for both, 7 a directory, 8 for writing
int32_t sceKernelFstat(int32_t d, uint8_t* out) {
    if (!known(d)) return kernel_error(kEBADF);
    std::memset(out, 0, 120);
    const uint16_t mode = d == 7 ? 0x41FF : 0x81FF;
    const int64_t size = int64_t(g_file.size());
    std::memcpy(out + 8, &mode, 2), std::memcpy(out + 72, &size, 8);
    return 0;
}
int64_t sceKernelPread(int32_t, void* to, uint64_t bytes, int64_t offset) {
    const uint64_t n = std::min<uint64_t>(bytes, uint64_t(offset) < g_file.size() ? g_file.size() - uint64_t(offset) : 0);
    if (n) std::memcpy(to, g_file.data() + offset, n);
    return int64_t(n);
}
int64_t sceKernelPwrite(int32_t d, const void* from, uint64_t bytes, int64_t offset) {
    if (d < 20 || uint64_t(offset) + bytes > g_file.size()) return kernel_error(kEBADF);            // by a descriptor of its own, and never behind the end
    std::memcpy(g_file.data() + offset, from, bytes);
    return int64_t(bytes);
}
int32_t sceKernelDup(int32_t) { return 20 + g_open++; }
int32_t sceKernelClose(int32_t) { --g_open; return 0; }
int32_t sceKernelFcntl(int32_t d, int32_t command, int64_t) { return command != 3 ? kernel_error(kEINVAL) : d == 5 ? 0 : d == 8 ? 1 : 2; }
const Export kFiles[] = {NUE_PS4_EXPORT(sceKernelFstat), NUE_PS4_EXPORT(sceKernelPread), NUE_PS4_EXPORT(sceKernelPwrite), NUE_PS4_EXPORT(sceKernelDup), NUE_PS4_EXPORT(sceKernelClose), NUE_PS4_EXPORT(sceKernelFcntl)};

uint64_t map(uint64_t at, uint64_t bytes, int protection, int flags, int descriptor = -1, int64_t offset = 0) {
    return guest::import<uint64_t>("libScePosix", "mmap", at, bytes, protection, flags, descriptor, offset);
}
bool no_map(int32_t error, uint64_t at, uint64_t bytes, int protection, int flags, int descriptor = -1, int64_t offset = 0) {
    services().set_errno(0);
    return map(at, bytes, protection, flags, descriptor, offset) == ~0ull && services().get_errno() == error;
}
template <class... A> bool posix_fails(int32_t error, const char* name, A... arguments) {
    services().set_errno(0);
    return guest::import<int32_t>("libScePosix", name, arguments...) == -1 && services().get_errno() == error;
}
}  // namespace

TEST_CASE(posix_calls) {
    constexpr int kAnon = 0x1002, kShared = 1, kPrivate = 2, kStack = 0x400, kVoid = 0x100;
    CHECK_EQ(k("getpagesize"), 0x4000);
    const uint64_t at = map(0, P + 1, 3, kAnon);
    CHECK(at != ~0ull && at % P == 0 && shows(at, at, at + 2 * P, 3, 17) && available() == 448 * kMiB - 2 * P);
    CHECK_EQ(guest::import<int32_t>("libScePosix", "mprotect", at, 1, 1), 0);
    CHECK(shows(at, at, at + P, 1, 17) && guest::import<int32_t>("libScePosix", "madvise", at, P, 5) == 0 && posix_fails(kEINVAL, "madvise", at, P, 11));
    CHECK(k("sceKernelMlock", at, 2 * P) == 0 && fails(kEINVAL, "sceKernelMlock", at, 0) && posix_fails(kEINVAL, "munlock", 0, P) && posix_fails(kEINVAL, "mlockall", 0) && k("sceKernelMlockall", 3) == 0);
    CHECK_EQ(guest::import<int32_t>("libScePosix", "munmap", at + P, P), 0);
    CHECK(posix_fails(kENOMEM, "mlock", at, 2 * P) && posix_fails(kENOMEM, "msync", at, 2 * P, 0) && posix_fails(kEINVAL, "msync", at + 1, P, 0) && posix_fails(kEINVAL, "msync", at, P, 3));
    CHECK(k("sceKernelMsync", at, 0, 0) == 0 && posix_fails(kEINVAL, "munmap", at, 0) && k("sceKernelMunmap", at, P) == 0);

    uint64_t stack = 0, empty = 0;
    CHECK_EQ(k("sceKernelMmap", 0, 4 * P, 3, kStack, -1, 0, &stack), 0);
    CHECK(shows(stack, stack, stack + 4 * P, 3, kIsFlexible | kIsStack | kIsCommitted) && k("sceKernelMunmap", stack, 4 * P) == 0);
    CHECK_EQ(k("sceKernelMmap", 0, 4 * P, 3, kVoid | 21 << 24, -1, 0, &empty), 0);
    CHECK(empty % (2 * kMiB) == 0 && shows(empty, empty, empty + 4 * P, 0, 0) && k("sceKernelMunmap", empty, 4 * P) == 0);
    CHECK(no_map(kEINVAL, 0, 0, 3, kAnon) && no_map(kEINVAL, 0, P, 3, kAnon, -1, P) && no_map(kEINVAL, 0, P, 3, kAnon, 5) && no_map(kEINVAL, 0, P, 1, kStack) && no_map(kEINVAL, at + 8, P, 3, kAnon | kFixed));
    CHECK(no_map(kEBADF, 0, P, 3, kPrivate) && no_map(kENOMEM, 0, 449 * kMiB, 3, kAnon) && fails(kEBADF, "sceKernelMmap", 0, P, 1, kPrivate, 99, 0, &empty));

    add_library("libkernel", "libkernel", kFiles, std::size(kFiles));   // the last table wins
    g_file.resize(2 * P + 100);
    for (size_t i = 0; i < g_file.size(); ++i) g_file[i] = uint8_t(i / 7);
    const auto same = [](uint64_t address, uint64_t offset, uint64_t bytes) { return !std::memcmp(reinterpret_cast<void*>(address), g_file.data() + offset, bytes); };
    const uint64_t view = map(0, g_file.size(), 3, kPrivate, 6);
    CHECK(view != ~0ull && same(view, 0, g_file.size()) && word(view + 2 * P + 104) == 0 && query(view).end == view + 3 * P && available() == 448 * kMiB);
    const uint8_t before = g_file[10];
    *reinterpret_cast<uint8_t*>(view + 10) ^= 0xFF;
    CHECK(k("sceKernelMunmap", view, 3 * P) == 0 && g_file[10] == before);                         // its own copy

    const uint64_t shared = map(0, P + 50, 3, kShared, 6, P + 8);       // from the middle of a page
    CHECK(shared % P == 8 && same(shared, P + 8, P + 50) && g_open == 1);
    *reinterpret_cast<uint8_t*>(shared) = 0xAB;
    CHECK(g_file[P + 8] != 0xAB && k("sceKernelMsync", shared - 8, 2 * P, 0) == 0 && g_file[P + 8] == 0xAB);
    *reinterpret_cast<uint8_t*>(shared + P) = 0xCD;                     // in the second page, which goes first
    CHECK(k("sceKernelMunmap", shared + P, 1) == 0 && g_file[2 * P + 8] == 0xCD && g_open == 1);
    *reinterpret_cast<uint8_t*>(shared + 1) = 0xEF;
    uint64_t over = shared - 8;
    CHECK(k("sceKernelMapFlexibleMemory", &over, P, 3, kFixed) == 0 && g_file[P + 9] == 0xEF);       // something else in its place
    CHECK(k("sceKernelMunmap", over, P) == 0 && g_open == 0);

    const uint64_t watched = map(0, P, 1, kShared, 6);                  // the title only looks, and the file changes by itself
    g_file[20] = 0x77;
    CHECK(k("sceKernelMunmap", watched, P) == 0 && g_file[20] == 0x77 && g_open == 0);
    const uint64_t later = map(0, P, 1, kShared, 6);                    // the right to write may come afterwards
    CHECK_EQ(k("sceKernelMprotect", later, P, 3), 0);
    *reinterpret_cast<uint8_t*>(later + 20) = 0x78;
    CHECK(k("sceKernelMunmap", later, P) == 0 && g_file[20] == 0x78 && g_open == 0);

    const uint64_t read_only = map(0, P, 3, kShared, 5);                // the console does not say that it cannot be written
    CHECK(shows(read_only, read_only, read_only + P, 1, 17) && k("sceKernelMprotect", read_only, P, 3) == 0 && shows(read_only, read_only, read_only + P, 1, 17) && k("sceKernelMunmap", read_only, P) == 0);
    CHECK(no_map(kEINVAL, 0, P, 1, kShared, 7) && no_map(kEACCES, 0, P, 1, kShared, 8) && no_map(kEACCES, 0, 4 * P, 1, kShared, 5) && no_map(kEACCES, 0, P, 1, kShared, 5, 3 * P) && no_map(kEBADF, 0, P, 1, kShared, 9));
    CHECK(all_given_back());
    guest::Stops stops;
    std::string text;
    try { k("mincore", at, P, 0); } catch (const guest::Stopped& s) { text = s.text; }
    CHECK(text.find("mincore") != std::string::npos);                   // what is not written says its name
}

// ---------------------------------------------------------------------------------------------------- anything, in any order, against a model of pages
TEST_CASE(random_operations) {
    constexpr int kPages = 48, kMemory = 40;
    struct Page { char kind = 'R'; int protection = 0, id = 0, offset = 0, name = 0; };             // R reserved, D direct, F flexible, 0 nothing
    const char* const names[] = {"anon", "one", "two"};
    const int protections[] = {0, 1, 2, 3, 0x10, 0x33, 0x13, 5};
    const int64_t memory = allocate(kMemory / 2 * P, 0);
    CHECK_EQ(allocate(kMemory / 2 * P, 3), memory + int64_t(kMemory / 2 * P));
    const uint64_t base = reserve(kPages * P);
    std::vector<Page> pages(kPages);
    std::vector<uint64_t> held(kMemory), flexible(kPages);              // what the first word of each page is
    for (int i = 0; i < kMemory; ++i) held[size_t(i)] = ~0ull;          // not written yet, so not known
    std::mt19937 random(20261228);
    const auto pick = [&](int n) { return int(random() % unsigned(n)); };
    const auto joined = [&](const Page& a, const Page& b) {
        if (a.kind != b.kind || a.kind == '0' || a.protection != b.protection || a.name != b.name) return false;
        return a.kind == 'R' || (a.id == b.id && a.offset + 1 == b.offset && (a.kind != 'D' || (a.offset < kMemory / 2) == (b.offset < kMemory / 2)));
    };
    int wrong = 0, id = 0, good[7] = {}, refused = 0, shown_twice = 0, refused_twice = 0;
    for (int step = 0; step < 700 && !wrong; ++step) {
        const int first = pick(kPages), n = 1 + pick(std::min(12, kPages - first)), operation = pick(7), p = protections[pick(8)], bits = p | (p >> 1 & 1);
        const uint64_t bytes = uint64_t(n) * P;
        uint64_t at = base + uint64_t(first) * P;
        const bool keep = pick(4) == 0, taken = std::any_of(pages.begin() + first, pages.begin() + first + n, [](const Page& x) { return x.kind != '0'; });
        const int flags = kFixed | (keep ? kNoOverwrite : 0), map_error = keep && taken ? kernel_error(kENOMEM) : 0;
        int32_t expected = map_error, got = 0;
        if (operation == 0) {
            const int from = pick(kMemory - n);
            const int direct = (p & 2 ? p | 1 : p) & ~4;
            bool twice = false;
            for (int i = 0; i < kPages; ++i) twice |= (keep || i < first || i >= first + n) && pages[size_t(i)].kind == 'D' && pages[size_t(i)].offset >= from && pages[size_t(i)].offset < from + n;
            if (twice && !space().aliases) { expected = kernel_error(kEBUSY); ++refused_twice; }
            if (twice && !expected) ++shown_twice;
            got = k("sceKernelMapNamedDirectMemory", &at, bytes, direct, flags, memory + int64_t(from) * int64_t(P), 0, names[1]);
            if (!expected) for (int i = 0; i < n; ++i) {
                pages[size_t(first + i)] = {'D', direct, 0, from + i, 1};
                if (got || !(direct & 2)) continue;
                held[size_t(from + i)] = random();
                word(at + uint64_t(i) * P) = held[size_t(from + i)];
            }
        } else if (operation == 1) {
            got = k("sceKernelMapFlexibleMemory", &at, bytes, p, flags);
            if (!expected) ++id;
            if (!expected) for (int i = 0; i < n; ++i) {
                pages[size_t(first + i)] = {'F', bits, id, i, 0};
                flexible[size_t(first + i)] = 0;
                if (got || !(p & 2)) continue;
                wrong += word(at + uint64_t(i) * P) != 0;
                flexible[size_t(first + i)] = random();
                word(at + uint64_t(i) * P) = flexible[size_t(first + i)];
            }
        } else if (operation == 2) {
            got = k("sceKernelReserveVirtualRange", &at, bytes, flags, 0);
            if (!expected) for (int i = 0; i < n; ++i) pages[size_t(first + i)] = {};
        } else if (operation == 3) {
            expected = 0;
            got = k("sceKernelMunmap", at + uint64_t(pick(int(P))), 1);
            pages[size_t(first)].kind = '0';
        } else if (operation == 4) {
            expected = 0;
            const int name = pick(3);
            got = k("sceKernelSetVirtualRangeName", at, bytes, names[name]);
            for (int i = 0; i < n; ++i) pages[size_t(first + i)].name = name;
        } else {
            expected = 0;
            got = k("sceKernelMprotect", at, bytes, p);
            for (int i = 0; i < n; ++i) {
                Page& x = pages[size_t(first + i)];
                if (x.kind == 'D') x.protection = bits & ~4;
                if (x.kind == 'F') x.protection = bits;
            }
        }
        wrong += got != expected;
        ++(got ? refused : good[operation]);

        uint64_t charged = 0;
        for (int i = 0; i < kPages; ++i) {
            const Page& x = pages[size_t(i)];
            const uint64_t here = base + uint64_t(i) * P;
            VirtualQueryInfo q{};
            const int32_t answer = k("sceKernelVirtualQuery", here + uint64_t(pick(int(P))), 0, &q, sizeof q);
            if (x.kind == '0') { wrong += answer != kernel_error(kEACCES); continue; }
            int low = i, high = i + 1;
            while (low > 0 && joined(pages[size_t(low - 1)], pages[size_t(low)])) --low;
            while (high < kPages && joined(pages[size_t(high - 1)], pages[size_t(high)])) ++high;
            wrong += answer || q.start != base + uint64_t(low) * P || q.end != base + uint64_t(high) * P || q.protection != x.protection || std::strcmp(q.name, names[x.name]);
            wrong += q.bits != (x.kind == 'D' ? 18 : x.kind == 'F' ? 17 : 0) || q.memory_type != (x.kind == 'D' && x.offset >= kMemory / 2 ? 3 : 0);
            wrong += q.offset != (x.kind == 'D' ? uint64_t(memory) + uint64_t(pages[size_t(low)].offset) * P : 0);
            charged += x.kind == 'F' ? P : 0;
            if (!x.protection || x.kind == 'R') continue;               // cannot be read
            const uint64_t value = x.kind == 'F' ? flexible[size_t(i)] : held[size_t(x.offset)];
            wrong += value != ~0ull && word(here) != value;
        }
        wrong += available() != 448 * kMiB - charged;
        if (wrong) std::printf("  step %d: operation %d on %d pages from page %d, protection %x, flags %x: %08x, expected %08x\n", step, operation, n, first, unsigned(p), unsigned(flags), unsigned(got), unsigned(expected));
    }
    CHECK_EQ(wrong, 0);
    std::printf("  direct %d, flexible %d, reserved %d, unmapped %d, named %d, protected %d; %d refused; shown twice %d, refused for it %d\n", good[0], good[1], good[2], good[3], good[4], good[5] + good[6],
                refused, shown_twice, refused_twice);
    for (int i = 1; i < 7; ++i) CHECK(good[i] > 30);                    // a model that agrees about nothing but errors says little
    CHECK(refused > 30 && (space().aliases ? good[0] > 30 && shown_twice > 10 : good[0] > 5 && refused_twice > 10));
    CHECK_EQ(k("sceKernelMunmap", base, kPages * P), 0);
    CHECK_EQ(k("sceKernelReleaseDirectMemory", memory, kMemory * P), 0);
    CHECK(range_is_free(base, kPages * P) && all_given_back());
}

TEST_CASE(memory_pools) {
    constexpr uint64_t B = 64 << 10;
    const uint64_t size = k<uint64_t>("sceKernelGetDirectMemorySize");
    int64_t store = -1;
    uint64_t at = 0;
    const auto stats = [&](int available_flushed, int available_cached, int used_flushed, int used_cached) {
        PoolBlockStats s{};
        const bool good = k("sceKernelMemoryPoolGetBlockStats", &s, sizeof s) == 0 && s.available_flushed == available_flushed && s.available_cached == available_cached &&
                          s.allocated_flushed == used_flushed && s.allocated_cached == used_cached;
        if (!good) std::printf("  blocks: %d %d %d %d\n", s.available_flushed, s.available_cached, s.allocated_flushed, s.allocated_cached);
        return good;
    };
    CHECK(fails(kEINVAL, "sceKernelMemoryPoolExpand", 0, size, B, P, &store) && fails(kEINVAL, "sceKernelMemoryPoolExpand", 0, size, P, 0, &store) && fails(kENOMEM, "sceKernelMemoryPoolExpand", 0, B, 2 * B, 0, &store));
    CHECK_EQ(k("sceKernelMemoryPoolExpand", 0, size, 32 * B, 0, &store), 0);
    CHECK(store == 0 && stats(32, 0, 0, 0));
    int32_t type = -1;
    int64_t start = 0, end = 0;
    CHECK(k("sceKernelGetDirectMemoryType", store, &type, &start, &end) == 0 && type == 3 && end == int64_t(32 * B) && fails(kEBUSY, "sceKernelReleaseDirectMemory", store, B));

    CHECK(fails(kEINVAL, "sceKernelMemoryPoolReserve", 0, 3 * B, 0, 0, &at) && fails(kEINVAL, "sceKernelMemoryPoolReserve", 0, 2 * kMiB, B, 0, &at) && fails(kEINVAL, "sceKernelMemoryPoolReserve", 0, 2 * kMiB, 0, 0x1000, &at));
    CHECK(fails(kEINVAL, "sceKernelMemoryPoolReserve", 0x7F0000000, 2 * kMiB, 0, kFixed, &at));
    CHECK_EQ(k("sceKernelMemoryPoolReserve", 0, 4 * kMiB, 0, 0, &at), 0);
    const uint64_t stop = at + 4 * kMiB;
    CHECK(at % (2 * kMiB) == 0 && shows(at + B, at, stop, 0, kIsPooled));
    CHECK_EQ(k("sceKernelMemoryPoolCommit", at + 2 * B, 2 * B, 0, 0x32, 0), 0);
    CHECK(shows(at + 3 * B, at + 2 * B, at + 4 * B, 0x33, kIsPooled | kIsCommitted, 2 * B) && shows(at, at, at + 2 * B, 0, 8) && shows(stop - 1, at + 4 * B, stop, 0, 8, 4 * B) && stats(30, 0, 0, 2));
    word(at + 2 * B) = 21;
    word(at + 3 * B) = 22;
    CHECK(fails(kEBUSY, "sceKernelMemoryPoolCommit", at, 3 * B, 0, 3, 0) && fails(kEINVAL, "sceKernelMemoryPoolCommit", at + P, B, 0, 3, 0) && fails(kEINVAL, "sceKernelMemoryPoolCommit", stop - B, 2 * B, 0, 3, 0));
    CHECK(fails(kENOMEM, "sceKernelMemoryPoolCommit", at + 4 * B, 31 * B, 0, 3, 0) && stats(30, 0, 0, 2) && fails(kEINVAL, "sceKernelMemoryPoolCommit", 0, B, 0, 3, 0));

    CHECK_EQ(k("sceKernelMprotect", at + 2 * B + P, B, 1), 0);          // no block as a whole
    CHECK(shows(at + 2 * B, at + 2 * B, at + 4 * B, 0x33, 24, 2 * B));
    CHECK_EQ(k("sceKernelMprotect", at + 2 * B + P, 2 * B, 1), 0);      // one
    CHECK(shows(at + 3 * B, at + 3 * B, at + 4 * B, 1, 24, 3 * B) && word(at + 3 * B) == 22);
    CHECK(fails(kEINVAL, "sceKernelMtypeprotect", at + 2 * B, P, 3, 1) && k("sceKernelMtypeprotect", at + 2 * B, 2 * B, 3, 0x33) == 0 && stats(30, 0, 2, 0));
    CHECK(shows(at + 2 * B, at + 2 * B, at + 4 * B, 0x33, 24, 2 * B, "anon", 3));
    CHECK_EQ(k("sceKernelSetVirtualRangeName", at + 3 * B, B, "third"), 0);
    CHECK(shows(at + 3 * B, at + 3 * B, at + 4 * B, 0x33, 24, 3 * B, "third", 3) && k("sceKernelSetVirtualRangeName", at + 3 * B, B, "anon") == 0);

    PoolBatchEntry e[4]{};
    e[0].operation = PoolOperation::Commit, e[0].range = {at + 8 * B, B, 3, 10};
    e[1].operation = PoolOperation::Move, e[1].move = {at + 20 * B, at + 2 * B, 2 * B};
    e[2].operation = PoolOperation::Decommit, e[2].range = {at + 8 * B, 2 * B, 0, 0};
    e[3].operation = PoolOperation(9);
    int32_t done = -1;
    CHECK(fails(kEINVAL, "sceKernelMemoryPoolBatch", e, 4, &done, 0) && done == 3 && stats(29, 1, 2, 0));
    CHECK(word(at + 20 * B) == 21 && word(at + 21 * B) == 22 && shows(at, at, at + 20 * B, 0, 8) && shows(at + 20 * B, at + 20 * B, at + 22 * B, 0x33, 24, 20 * B, "anon", 3));
    CHECK(fails(kEINVAL, "sceKernelMemoryPoolMove", at, at + 2 * B, B, 0) && fails(kEBUSY, "sceKernelMemoryPoolMove", at + 21 * B, at + 20 * B, B, 0));
    CHECK_EQ(k("sceKernelMemoryPoolCommit", at + 30 * B, 30 * B, 3, 0x33, 0), 0);                  // the last cached block is flushed for it
    CHECK(stats(0, 0, 32, 0));
    for (uint64_t i = 30; i < 60; ++i) word(at + i * B) = i;
    for (uint64_t i = 30; i < 60; ++i) CHECK_EQ(word(at + i * B), i);

    uint64_t s = 0, t = 0;
    uint32_t protection = 0;
    CHECK(k("sceKernelQueryMemoryProtection", at + 40 * B, &s, &t, &protection) == 0 && s == at + 30 * B && t == at + 60 * B && protection == 0x33);
    CHECK(fails(kEINTR, "sceKernelMunmap", at, 2 * kMiB) && word(at + 59 * B) == 59 && (s = at, fails(kEINTR, "sceKernelMapFlexibleMemory", &s, P, 3, kFixed)));
    CHECK_EQ(k("sceKernelMunmap", at, 4 * kMiB), 0);
    CHECK(nothing_at(at) && stats(32, 0, 0, 0) && range_is_free(at, 4 * kMiB));
}

TEST_CASE(page_tables) {
    int32_t total = 0, free = 0, gpu_total = 0, gpu_free = 0, now = 0, gpu_now = 0;
    CHECK_EQ(k("sceKernelGetPageTableStats", &total, &free, &gpu_total, &gpu_free), 0);
    CHECK(total > 0 && free <= total && gpu_free <= gpu_total);
    uint64_t at = 0;
    CHECK_EQ(k("sceKernelMapFlexibleMemory", &at, 6 * kMiB, 3, 0), 0);
    CHECK_EQ(k("sceKernelGetPageTableStats", &total, &now, &gpu_total, &gpu_now), 0);
    CHECK(free - now >= 2 && free - now <= 4 && gpu_now == gpu_free && k("sceKernelMunmap", at, 6 * kMiB) == 0);
}

// ---------------------------------------------------------------------------------------------------- a program of the first years, which asks for less flexible memory
TEST_CASE(an_old_program) {
    namespace writer = nue::ps4test;
    uint64_t at = 0;
    CHECK(fails(kEINVAL, "sceKernelMapFlexibleMemory", &at, P, 3, kFixed));                        // the newest edition, before there is a program
    writer::ImageWriter w(writer::ImageKind::Program, "eboot", {.sdk_version = 0x01500001});
    w.process_parameters({.flexible_memory = 128 * kMiB});
    const writer::WrittenImage image = w.finish();
    std::string error;
    const Module* program = load_module(image.file.data(), image.file.size(), {"/app0/eboot.bin"}, &error);
    CHECK(program && link_modules(&error));
    CHECK_STR(error.c_str(), "");
    if (!program) return;

    uint64_t size = 0;
    CHECK(k("sceKernelConfiguredFlexibleMemorySize", &size) == 0 && size == 128 * kMiB && available() == size);
    CHECK_EQ(k<uint64_t>("sceKernelGetDirectMemorySize"), (5248 - 128 - 128 - 64) * kMiB);          // without the extra part, which this edition has to ask for
    CHECK(k("sceKernelMapFlexibleMemory", &at, P, 3, kFixed) == 0 && at != 0 && k("sceKernelMunmap", at, P) == 0);      // a fixed address of 0 is no fixed address
    at = 0;
    CHECK(fails(kEINVAL, "sceKernelMapFlexibleMemory", &at, 129 * kMiB, 3, 0));                     // ENOMEM only since 3.50
    const int64_t memory = allocate(2 * P);
    CHECK_EQ(k("sceKernelMapDirectMemory", &at, 2 * P, 6, 0x400, memory, 0), 0);                    // flags and protections of mmap
    CHECK(shows(at, at, at + 2 * P, 3, 18, uint64_t(memory)) && fails(kEINVAL, "sceKernelMapDirectMemory", &at, P, 3, 0x1000, memory, 0) && fails(kEINVAL, "sceKernelMapDirectMemory", &at, P, 8, 0, memory, 0));
    CHECK_EQ(k("sceKernelReleaseDirectMemory", memory, 2 * P), 0);
    at = 0;
    CHECK_EQ(k("sceKernelMemoryPoolReserve", 0, 2 * kMiB, 0, 0, &at), 0);
    uint64_t start = 0, end = 0;
    uint32_t protection = 0;
    CHECK(k("sceKernelMemoryPoolCommit", at, 64 << 10, 0, 3, 0) == 0 && k("sceKernelQueryMemoryProtection", at + kMiB, &start, &end, &protection) == 0);
    CHECK(start == at && end == at + 2 * kMiB && protection == 0x33 && k("sceKernelMunmap", at, 2 * kMiB) == 0);         // the pool, not its blocks

    // its image, which the bridge loaded and nobody noted
    CHECK_EQ(program->segments.size(), size_t(3));
    for (const ModuleSegment& s : program->segments) CHECK(shows(s.address, s.address, s.address + (s.bytes + P - 1) / P * P, int(s.protection), kIsFlexible | kIsCommitted, 0, "eboot.bin"));
    const uint64_t data = program->segments.back().address;
    RangeInfo r;
    CHECK(system::find_range(data, false, r) && r.kind == RangeKind::Image && k("sceKernelMprotect", data, P, 1) == 0 && query(data).protection == 1 && k("sceKernelMprotect", data, P, 3) == 0);
}

TEST_CASE(the_faster_model) {
    const uint64_t size = k<uint64_t>("sceKernelGetDirectMemorySize");
    CHECK_EQ(size, (5888 - 448 - 64) * kMiB);
    CHECK(space().physical_bytes >= size);
    int64_t last = -1;
    uint64_t at = 0;
    CHECK_EQ(k("sceKernelAllocateDirectMemory", int64_t(size - P), size, P, 0, 0, &last), 0);       // there is memory behind all of it
    CHECK_EQ(k("sceKernelMapDirectMemory", &at, P, 3, 0, last, 0), 0);
    word(at + P - 8) = 5888;
    CHECK(word(at + P - 8) == 5888 && last == int64_t(size - P) && k("sceKernelReleaseDirectMemory", last, P) == 0);
    CHECK(all_given_back());
}

static void everything() {
    RUN(layouts);
    RUN(direct_memory);
    RUN(direct_mappings);
    RUN(flexible_memory);
    RUN(address_space);
    RUN(in_batches);
    RUN(posix_calls);
    RUN(random_operations);
    RUN(memory_pools);
    RUN(page_tables);
    RUN(an_old_program);
}
static void again(const char* program, const char* how) {
#if defined(__APPLE__) && TARGET_OS_IPHONE
    std::printf("  no process can be started here: \"%s\" has not run\n", how);
#else
    std::string command = std::string("\"") + program + "\" " + how;
#if defined(_WIN32)
    command = "\"" + command + "\"";                                   // cmd takes the first and the last one away
#endif
    std::printf("---- %s\n", how);
    CHECK_EQ(std::system(command.c_str()), 0);
#endif
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set_terminate(nue_test::on_terminate);
    const std::string how = argc > 1 ? argv[1] : "";
    if (how == "one-address") {
        SpaceConfig config;
        config.aliases = false;
        std::string error;
        CHECK(create_space(config, &error) && !space().aliases);
        CHECK_STR(error.c_str(), "");
    }
    SystemConfig config;
    config.neo = how == "neo";
    add_system(config);
    if (config.neo) RUN(the_faster_model); else everything();
    if (how.empty()) {
        again(argv[0], "one-address");
        again(argv[0], "neo");
    }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
