// Vector loads and stores as recompiled code: at each of the 16 places in a block, on ordinary memory and, in the configuration with slow_above, through the bridge's
// hooks; and what the recompiler makes of the two parts of an unaligned access.
#include "guest.h"
#include "altivec/model.hpp"
#include "altivec/memory_list.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr uint32_t kMemory = 256, kDevice = PPC_SLOW_ABOVE;
struct Access { uint32_t address, bytes; bool store; };

struct Machine {
    Program program;
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCHooks<PPCContext> hooks = PPCHooks<PPCContext>::defaults();
    PPCContext ctx;
    alignas(64) uint8_t memory[kMemory] = {};                           // at guest address 0
    uint8_t device[kMemory] = {};                                       // at slow_above, behind the hooks
    std::vector<Access> accesses;
    std::vector<uint32_t> words = vector_memory_words();

    uint32_t at(const char* name) const {
        for (const FunctionSeed& f : program.functions) if (f.name == name) return f.address;
        CHECK(false);
        return 0;
    }
};
Machine& m() { static Machine machine; return machine; }

uint64_t load_device(PPCContext&, uint8_t*, uint32_t address, uint32_t bytes) {
    m().accesses.push_back({address, bytes, false});
    uint64_t v = 0;
    for (uint32_t k = 0; k < bytes; ++k) v = v << 8 | m().device[(address - kDevice + k) % kMemory];
    return v;
}
void store_device(PPCContext&, uint8_t*, uint32_t address, uint64_t value, uint32_t bytes) {
    m().accesses.push_back({address, bytes, true});
    for (uint32_t k = 0; k < bytes; ++k) m().device[(address - kDevice + k) % kMemory] = uint8_t(value >> (8 * (bytes - 1 - k)));
}

uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
Bytes some_bytes() { Bytes b{}; for (uint8_t& x : b) x = uint8_t(noise() >> 24); return b; }
PPCVRegister to_register(const Bytes& b) { PPCVRegister r; for (size_t k = 0; k < 16; ++k) r.u8[15 - k] = b[k]; return r; }
Bytes from_register(const PPCVRegister& r) { Bytes b{}; for (size_t k = 0; k < 16; ++k) b[k] = r.u8[15 - k]; return b; }

// Where a test works: ordinary memory, or the device.
struct Place { uint32_t base; uint8_t* bytes; };
std::vector<Place> places() {
    std::vector<Place> p = {{0, m().memory}};
    if (kDevice) p.push_back({kDevice, m().device});
    return p;
}
void fill(const Place& p) { for (uint32_t k = 0; k < kMemory; ++k) p.bytes[k] = uint8_t(noise() >> 24); m().accesses.clear(); }
void call(uint32_t address) { ppc_call(m().ctx, m().memory, address); }

struct Kind { uint32_t size; bool store; int part; int count; };         // part: 1 left, 2 right. count: lvsl 1, lvsr 2. size: 16, or that of an element
Kind kind(tool::Op op) {
    using tool::Op;
    switch (op) {
        case Op::lvebx: return {1, false, 0, 0};
        case Op::lvehx: return {2, false, 0, 0};
        case Op::lvewx: return {4, false, 0, 0};
        case Op::stvebx: return {1, true, 0, 0};
        case Op::stvehx: return {2, true, 0, 0};
        case Op::stvewx: return {4, true, 0, 0};
        case Op::lvx: case Op::lvxl: return {16, false, 0, 0};
        case Op::stvx: case Op::stvxl: return {16, true, 0, 0};
        case Op::lvlx: case Op::lvlxl: return {16, false, 1, 0};
        case Op::lvrx: case Op::lvrxl: return {16, false, 2, 0};
        case Op::stvlx: case Op::stvlxl: return {16, true, 1, 0};
        case Op::stvrx: case Op::stvrxl: return {16, true, 2, 0};
        case Op::lvsl: return {16, false, 0, 1};
        case Op::lvsr: return {16, false, 0, 2};
        default: return {0, false, 0, 0};
    }
}

TEST_CASE(every_access_at_every_place) {
    int runs = 0;
    for (size_t n = 0; n < m().words.size(); ++n) {
        const tool::Insn i = tool::decode(m().words[n], vector_memory_function(n), tool::profile(Cpu::Cell));
        const Kind k = kind(i.op);
        const bool hint = i.op == tool::Op::dst || i.op == tool::Op::dstst || i.op == tool::Op::dss;
        CHECK((k.size != 0) != hint);
        for (const Place& p : places())
            for (uint32_t where = 64; where < 128; ++where) {
                fill(p);
                const Bytes before = some_bytes();
                PPCContext& c = m().ctx;
                for (PPCVRegister& v : c.v) v = to_register(before);
                const uint32_t part = uint32_t(noise()) & 0x3F, address = p.base + where;
                c.r4.u64 = 0x5555555500000000ull | uint32_t(address - part);                                 // only 32 bits of a sum are an address
                c.r5.u64 = 0xFFFFFFFF00000000ull | (i.ra() ? part : address);
                std::vector<uint8_t> bytes(p.bytes, p.bytes + kMemory), other(m().memory, m().memory + kMemory);
                call(i.address);
                ++runs;

                Bytes expected = before;
                const uint32_t block = where & ~15u, from = where & 15;
                bool open[16] = {};
                if (k.count) { for (uint32_t b = 0; b < 16; ++b) expected[b] = uint8_t((k.count == 1 ? from : 16 - from) + b); }
                else if (k.store) {
                    if (k.size < 16) { const uint32_t at = from & ~(k.size - 1); std::copy_n(&before[at], k.size, &bytes[block + at]); }
                    else for (uint32_t b = 0; b < 16; ++b)
                        if (k.part == 0) bytes[block + b] = before[b];
                        else if (k.part == 1 ? from + b < 16 : b < from) bytes[k.part == 1 ? where + b : block + b] = before[k.part == 1 ? b : 16 - from + b];
                } else if (!hint)
                    for (uint32_t b = 0; b < 16; ++b) {
                        if (k.part == 0) expected[b] = bytes[block + b];
                        else if (k.part == 1) expected[b] = from + b < 16 ? bytes[where + b] : 0;
                        else expected[b] = b >= 16 - from ? bytes[block + b - (16 - from)] : 0;
                        open[b] = k.size < 16 && b / k.size != from / k.size;                                // the architecture leaves the other elements open
                    }
                const Bytes found = from_register(c.v3);
                bool good = std::equal(bytes.begin(), bytes.end(), p.bytes) && (p.base == 0 || std::equal(other.begin(), other.end(), m().memory));
                for (size_t b = 0; b < 16; ++b) good = good && (open[b] || found[b] == expected[b]);
                for (size_t r = 0; r < 32; ++r) good = good && (r == 3 || from_register(c.v[r]) == before);
                // What a device sees: an element in its own size, a block as two halves, single bytes of a part.
                uint32_t moved = 0;
                for (const Access& a : m().accesses) {
                    good = good && a.store == k.store && a.bytes == (k.size < 16 ? k.size : k.store && k.part ? 1u : 8u) && a.address % a.bytes == 0;
                    moved += a.bytes;
                }
                const uint32_t wanted = p.base == 0 || hint || k.count ? 0 : k.size < 16 ? k.size : k.part == 0 ? 16 : k.part == 1 ? (k.store ? 16 - from : 16) : from == 0 ? 0 : k.store ? from : 16;
                good = good && moved == wanted;
                CHECK(good);
                if (!good) { std::printf("  %s at 0x%x\n", tool::text(i).c_str(), address); break; }
            }
    }
    std::printf("  %d forms, %d runs\n", int(m().words.size()), runs);
    CHECK(runs >= 46 * 64);
}

// lvrx of an aligned address loads nothing, so it may stand where no memory is: the end of a mapping.
TEST_CASE(no_access_past_the_end) {
    PPCContext& c = m().ctx;
    for (size_t n = 0; n < m().words.size(); ++n) {
        const tool::Insn i = tool::decode(m().words[n], vector_memory_function(n), tool::profile(Cpu::Cell));
        if (i.op != tool::Op::lvrx || i.ra() != 0) continue;
        std::vector<uint8_t> page(64);
        uint8_t* const aligned = page.data() + (16 - reinterpret_cast<uintptr_t>(page.data()) % 16) % 16;
        c.r5.u64 = 0xDFFFFFF0u;                                         // more than 3 GiB further on
        c.v3 = to_register(some_bytes());
        ppc_call(c, aligned, i.address);
        CHECK(from_register(c.v3) == Bytes{});
    }
}

Bytes joined(const uint8_t* at, uint32_t left, uint32_t right) {        // what lvlx, lvrx and vor say
    Bytes b{};
    for (uint32_t k = 0; k < 16 - (left & 15); ++k) b[k] = at[left + k];
    for (uint32_t k = 0; k < (right & 15); ++k) b[16 - (right & 15) + k] |= at[(right & ~15u) + k];
    return b;
}
void set(uint32_t r4, uint32_t r5, uint32_t r7 = 0) { m().ctx.r4.u64 = r4; m().ctx.r5.u64 = r5; m().ctx.r7.u64 = r7; }

TEST_CASE(pairs) {
    PPCContext& c = m().ctx;
    for (const Place& p : places())
        for (uint32_t from = 64; from < 80; ++from)
            for (uint32_t to = 128; to < 144; ++to) {
                for (const char* name : {"copy", "copy_backwards"}) {
                    fill(p);
                    std::vector<uint8_t> bytes(p.bytes, p.bytes + kMemory);
                    std::copy_n(&bytes[from], 16, &bytes[to]);
                    set(p.base + from, p.base + to);
                    call(m().at(name));
                    CHECK(std::equal(bytes.begin(), bytes.end(), p.bytes));
                }
                fill(p);
                std::vector<uint8_t> bytes(p.bytes, p.bytes + kMemory);
                for (uint32_t k = 0; k < 48; ++k) bytes[to + k] = bytes[from + k];
                set(p.base + from, p.base + to, 3);
                call(m().at("copy_loop"));
                CHECK(std::equal(bytes.begin(), bytes.end(), p.bytes));

                // Any two addresses.
                fill(p);
                const uint32_t second = 64 + uint32_t(noise()) % 64;
                set(p.base + from, p.base + second);
                call(m().at("join_any"));
                CHECK(from_register(c.v3) == joined(p.bytes, from, second));
                const Bytes v = some_bytes();
                bytes.assign(p.bytes, p.bytes + kMemory);
                for (uint32_t k = 0; k < 16 - (to & 15); ++k) bytes[to + k] = v[k];
                for (uint32_t k = 0; k < (second & 15); ++k) bytes[(second & ~15u) + k] = v[16 - (second & 15) + k];
                c.v3 = to_register(v);
                set(p.base + to, p.base + second);
                call(m().at("store_any"));
                CHECK(std::equal(bytes.begin(), bytes.end(), p.bytes));
            }
}

TEST_CASE(not_pairs) {
    PPCContext& c = m().ctx;
    for (const Place& p : places())
        for (uint32_t from = 64; from < 80; ++from) {
            // The store falls onto the bytes that were loaded: the join has the old ones.
            fill(p);
            const Bytes old = joined(p.bytes, from, from + 16), v = some_bytes();
            c.v2 = to_register(v);
            set(p.base + from, p.base + from);
            call(m().at("store_between"));
            CHECK(from_register(c.v3) == old && std::equal(v.begin(), v.end(), p.bytes + 64));

            fill(p);
            set(p.base + from, 0);
            call(m().at("address_moves"));
            CHECK(from_register(c.v3) == joined(p.bytes, from, from + 16));

            for (const uint32_t jump : {0u, 1u}) {                      // r7 is 0: the lvlx is left out, and v0 is what it was
                const Bytes stale = some_bytes();
                c.v0 = to_register(stale);
                set(p.base + from, 0, jump);
                call(m().at("left_out"));
                Bytes expected = joined(p.bytes, from, from + 16);
                if (!jump) for (uint32_t k = 0; k < 16; ++k) expected[k] = uint8_t(stale[k] | (k >= 16 - (from & 15) ? p.bytes[64 + 16 + k - (16 - (from & 15))] : 0));
                CHECK(from_register(c.v3) == expected);
            }
            set(p.base + from, 0);
            call(m().at("joined_twice"));
            const Bytes both = joined(p.bytes, from, from + 16);
            CHECK(from_register(c.v3) == both && from_register(c.v7) == both && from_register(c.v8) == both);         // the parts have no byte in common

            for (const char* name : {"three_stores", "load_between_stores"}) {
                const bool three = name[0] == 't';
                fill(p);
                std::vector<uint8_t> bytes(p.bytes, p.bytes + kMemory);
                c.v3 = to_register(v);
                std::copy(v.begin(), v.begin() + 16 - (from & 15), &bytes[from]);
                const Bytes seen = [&] { Bytes b{}; std::copy_n(&bytes[64], 16, b.begin()); return b; }();
                std::copy(v.begin(), v.end(), &bytes[from]);
                if (three) std::copy(v.begin(), v.begin() + 16 - (from & 15), &bytes[from + 96]);
                set(p.base + from, p.base + (three ? from + 96 : 64));
                call(m().at(name));
                CHECK(std::equal(bytes.begin(), bytes.end(), p.bytes) && (three || from_register(c.v7) == seen));
            }

            set(p.base + from, 0);
            call(m().at("permuted"));
            CHECK(std::equal(c.v3.u8, c.v3.u8 + 16, std::reverse_iterator(p.bytes + from + 16)));
        }
}
}  // namespace

int main(int argc, char** argv) {
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", m().program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    ppc_add_module(m().table, guest_module);
    m().hooks.load = &load_device;
    m().hooks.store = &store_device;
    ppc_clear(m().ctx, m().table, m().hooks);
    if (guest_module.code_hash != code_hash(m().program)) return 1;
    RUN(every_access_at_every_place);
    if (kDevice == 0) RUN(no_access_past_the_end);
    RUN(pairs);
    RUN(not_pairs);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
