// Runs every load and store of list.hpp as recompiled code, at aligned and at odd addresses, and compares all registers and the memory around with the model of
// reference.hpp. The same file tests a guest that was recompiled with slow_above: from that address on an access has to arrive at the bridge's hooks, with its
// width, its address and its value, and nowhere else.
#include "guest.h"
#include "memory/list.hpp"
#include "memory/reference.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <algorithm>
#include <map>
#include <memory>
#include <thread>
#include <type_traits>

using namespace nue::legacy;
using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
constexpr bool kCell = std::is_same_v<PPCContext, PPCContextCell>;
constexpr Cpu kCpu = kCell ? Cpu::Cell : Cpu::Gekko;
constexpr uint64_t kSeen = kCell ? ~uint64_t(0) : 0xFFFFFFFFu;
constexpr uint32_t kSlowFrom = PPC_SLOW_ABOVE, kPage = 4096, kBlock = kCell ? 128 : 32;
constexpr uint32_t kData = 0x80100000, kLast = 0xBFFFF000, kDevice = 0xC0000000;

PPCFunctionTable* g_table;
PPCHooks<PPCContext> g_hooks;
uint8_t* base;
std::vector<Access> g_log;                                              // what the hooks were asked
std::map<uint32_t, std::vector<uint8_t>> g_devices, g_pages;            // by page: memory behind the hooks, and what the model says is in a page

uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
bool slow(uint32_t address) { return kSlowFrom != 0 && address >= kSlowFrom; }
uint8_t* bytes_at(uint32_t address) { return slow(address) ? g_devices[address & ~(kPage - 1)].data() + (address & (kPage - 1)) : base + address; }

uint64_t device_load(PPCContext&, uint8_t*, uint32_t address, uint32_t n) {
    uint64_t v = 0;
    for (uint32_t k = 0; k < n; ++k) v = v << 8 | *bytes_at(address + k);
    g_log.push_back({address, n, v, false});
    return v;
}
void device_store(PPCContext&, uint8_t*, uint32_t address, uint64_t v, uint32_t n) {
    for (uint32_t k = 0; k < n; ++k) *bytes_at(address + k) = uint8_t(v >> 8 * (n - 1 - k));
    g_log.push_back({address, n, v, true});
}
void make_page(uint32_t page) {
    std::vector<uint8_t> bytes(kPage);
    for (uint8_t& b : bytes) b = uint8_t(noise() >> 24);
    if (slow(page)) g_devices[page] = bytes;
    else std::memcpy(base + page, bytes.data(), kPage);
    g_pages[page] = std::move(bytes);
}

[[maybe_unused]] void put_float(PPCRegister& r, const uint64_t (&f)[2]) { r.u64 = f[0]; }
[[maybe_unused]] void put_float(PPCFRegister& r, const uint64_t (&f)[2]) { r.u64 = f[0]; r.ps1_u64 = f[1]; }
[[maybe_unused]] void get_float(const PPCRegister& r, uint64_t (&f)[2]) { f[0] = r.u64; }
[[maybe_unused]] void get_float(const PPCFRegister& r, uint64_t (&f)[2]) { f[0] = r.u64; f[1] = r.ps1_u64; }
void put(PPCContext& c, const Machine& m) {
    for (int n = 0; n < 32; ++n) { c.r[n].u64 = m.g.r[n]; put_float(c.f[n], m.f[n]); }
    c.xer.set(m.g.xer);
}
Machine get(const PPCContext& c, const Machine& before) {
    Machine m = before;                                                 // the second halves that a Cell does not have stay as they are
    for (int n = 0; n < 32; ++n) { m.g.r[n] = c.r[n].u64; get_float(c.f[n], m.f[n]); }
    m.g.xer = c.xer.get();
    return m;
}
bool same(const Machine& a, const Machine& b) {
    for (int n = 0; n < 32; ++n) if (((a.g.r[n] ^ b.g.r[n]) & kSeen) || a.f[n][0] != b.f[n][0] || a.f[n][1] != b.f[n][1]) return false;
    return a.g.xer == b.g.xer;
}
void report(const tool::Insn& i, uint32_t at, const Machine& expected, const Machine& found, const char* what) {
    ++nue_test::failures();
    static int shown;
    if (++shown > 40) return;
    std::printf("  FAIL %s at %08x: %s\n", text(i).c_str(), at, what);
    for (int n = 0; n < 32; ++n) {
        if ((expected.g.r[n] ^ found.g.r[n]) & kSeen) std::printf("       r%d is %llx, not %llx\n", n, (unsigned long long)(found.g.r[n] & kSeen), (unsigned long long)(expected.g.r[n] & kSeen));
        for (int half = 0; half < 2; ++half)
            if (expected.f[n][half] != found.f[n][half]) std::printf("       f%d, half %d, is %llx, not %llx\n", n, half, (unsigned long long)found.f[n][half], (unsigned long long)expected.f[n][half]);
    }
}

uint32_t some_single() {
    constexpr uint32_t kEdges[] = {0, 0x80000000, 1, 0x007FFFFF, 0x80400000, 0x00800000, 0x3F800000, 0x7F7FFFFF, 0x7F800000, 0xFF800000, 0x7FC00000, 0x7F800001, 0xFFFFFFFF};
    const uint64_t n = noise() >> 20;
    return n & 1 ? kEdges[(n >> 1) % std::size(kEdges)] : uint32_t(n >> 1);
}

// Sets the registers of an address so that it is `at`, with something in the upper halves that must not matter. Returns the address, which is another one when the
// instruction has no register to say it with.
uint32_t aim(Registers& g, const tool::Insn& i, uint32_t at) {
    const uint32_t a = i.bits(11, 16), b = i.bits(16, 21), opcode = i.word >> 26;
    const bool immediate_string = i.op == tool::Op::lswi || i.op == tool::Op::stswi, from_register = a != 0 || MemoryModel::updates(i);
    const uint64_t above = noise() << 32;
    if (opcode == 31 && !immediate_string) {
        if (!from_register) g.r[b] = at | above;
        else { g.r[b] = noise() & 1 ? noise() : extended(noise(), 9); g.r[a] = at - g.r[b] + above; }
    } else if (from_register) {
        g.r[a] = 0;
        Registers zero;
        g.r[a] = at - MemoryModel::address(zero, i, true) + above;
    }
    return uint32_t(MemoryModel::address(g, i, true));
}
std::vector<Access> in_bytes(const std::vector<Access>& log) {
    std::vector<Access> out;
    for (const Access& a : log) for (uint32_t k = 0; k < a.bytes; ++k) out.push_back({a.address + k, 1, a.value >> 8 * (a.bytes - 1 - k) & 0xFF, a.store});
    return out;
}
bool among(tool::Op op, std::initializer_list<tool::Op> list) { return std::find(list.begin(), list.end(), op) != list.end(); }

void run(PPCContext& c, const tool::Insn& i, uint32_t wanted) {
    using tool::Op;
    Machine before;
    for (int n = 0; n < 32; ++n) {
        before.g.r[n] = noise();
        const bool single = among(i.op, {Op::stfs, Op::stfsu, Op::stfsx, Op::stfsux});
        before.f[n][0] = single ? double_of_single(some_single()) : noise();
        before.f[n][1] = noise();
    }
    before.g.xer = uint32_t(noise()) & (kSo | kOv | kCa | 0x7F);
    const uint32_t at = aim(before.g, i, wanted), page = at & ~(kPage - 1);
    if (!g_pages.contains(page)) { CHECK(!"an address without a page"); return; }
    std::vector<uint8_t>& bytes = g_pages[page];
    if (among(i.op, {Op::lfs, Op::lfsu, Op::lfsx, Op::lfsux})) {
        const uint32_t v = some_single();
        for (uint32_t k = 0; k < 4; ++k) *bytes_at(at + k) = bytes[at + k - page] = uint8_t(v >> (24 - 8 * k));
    }

    Machine expected = before;
    MemoryModel model(expected, kCell, kBlock, page, bytes);
    ++nue_test::checks();
    if (!model.run(i) || model.outside) { ++nue_test::failures(); std::printf("  the model cannot do %s at %08x\n", text(i).c_str(), at); return; }
    put(c, before);
    g_log.clear();
    ppc_call(c, base, i.address);
    const Machine found = get(c, before);
    if (!same(expected, found)) report(i, at, expected, found, "registers");
    if (std::memcmp(bytes_at(page), bytes.data(), kPage) != 0) {
        report(i, at, expected, expected, "memory");
        std::memcpy(bytes_at(page), bytes.data(), kPage);
    }
    // The strings may move words where the model moves bytes; everything else goes to the hooks as it is.
    const bool string = among(i.op, {Op::lswi, Op::stswi, Op::lswx, Op::stswx});
    const std::vector<Access> asked = string ? in_bytes(g_log) : g_log;
    if (slow(at) ? asked != model.log : !asked.empty()) report(i, at, expected, expected, "what the hooks were asked");
}

const std::vector<uint32_t>& words() { static const std::vector<uint32_t> w = memory_words(kCpu); return w; }
tool::Insn instruction(uint32_t word) {
    const auto found = std::find(words().begin(), words().end(), word);
    CHECK(found != words().end());
    return tool::decode(word, memory_function(size_t(found - words().begin())), tool::profile(kCpu));
}

TEST_CASE(against_the_model) {
    PPCContext c;
    ppc_clear(c, *g_table, g_hooks);
    const int checks = nue_test::checks();
    int tried = 0;
    for (size_t n = 0; n < words().size(); ++n) {
        const tool::Insn i = tool::decode(words()[n], memory_function(n), tool::profile(kCpu));
        if (among(i.op, {tool::Op::lwarx, tool::Op::ldarx, tool::Op::stwcx_rc, tool::Op::stdcx_rc})) continue;
        CHECK(g_table->find(i.address) != g_table->miss());
        ++tried;
        for (uint32_t round = 0; round < 64; ++round) {
            const uint32_t place = round < 4 ? 0x100 + round : 0x100 + uint32_t(noise() >> 30) % 0xD00;
            run(c, i, kData + place);
            run(c, i, kLast + place);
            if (kSlowFrom != 0) run(c, i, kDevice + (round == 0 ? 0 : place));                    // the first address behind the hooks, too
        }
    }
    const int done = nue_test::checks() - checks;
    std::printf("  %d instructions, %d checks\n", tried, done);
    CHECK(tried > (kCell ? 540 : 450));
    CHECK_EQ(done, tried * (1 + 64 * (kSlowFrom != 0 ? 3 : 2)));
}

uint32_t word_at(uint32_t address) { const uint8_t* p = base + address; return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void set_word(uint32_t address, uint32_t v) { for (uint32_t k = 0; k < 4; ++k) base[address + k] = uint8_t(v >> (24 - 8 * k)); }

// lwarx and stwcx.: the store happens while nobody has changed what was read, once, and CR0 tells. A store of the same value goes unnoticed: that is the one way in
// which a reservation of the recompiled code is weaker than the processor's.
TEST_CASE(reservations) {
    using tool::encode;
    using tool::Op;
    PPCContext c;
    ppc_clear(c, *g_table, g_hooks);
    const auto call = [&](const tool::Insn& i) { ppc_call(c, base, i.address); };
    constexpr uint32_t at = kData + 0x40, none = 0x1111, first = 0x11223344, second = 0xAABBCCDD;
    for (const int32_t left : {4, 0}) {
        const tool::Insn load = instruction(encode(Op::lwarx, {6, left, 5})), store = instruction(encode(Op::stwcx_rc, {6, left, 5}));
        c.r4.u64 = 0x20;
        c.r5.u64 = left ? at - 0x20 : at;
        set_word(at, first);
        set_word(at + 4, none);
        c.xer.so = 0;
        c.cr0.set(15);
        c.r6.u64 = second;
        call(store);                                                    // nothing was reserved
        CHECK_EQ(c.cr0.get(), 0u);
        CHECK_EQ(word_at(at), first);

        c.r6.u64 = ~uint64_t(0);
        call(load);
        CHECK_EQ(c.r6.u64, uint64_t(first));
        c.r6.u64 = second;
        c.xer.so = 1;
        call(store);
        CHECK_EQ(c.cr0.get(), 3u);                                      // EQ, and SO from XER
        CHECK_EQ(word_at(at), second);
        c.r6.u64 = first;
        call(store);                                                    // the first one ended the reservation
        CHECK_EQ(c.cr0.get(), 1u);
        CHECK_EQ(word_at(at), second);

        call(load);
        set_word(at, 0x55);                                             // somebody else
        c.r6.u64 = first;
        call(store);
        CHECK_EQ(c.cr0.get(), 1u);
        CHECK_EQ(word_at(at), 0x55u);

        call(load);
        set_word(at + 4, 0x66);                                         // a neighbour
        c.r6.u64 = first;
        call(store);
        CHECK_EQ(c.cr0.get(), 3u);
        CHECK_EQ(word_at(at), first);
        CHECK_EQ(word_at(at + 4), 0x66u);
    }
    if (kCell) {
        const tool::Insn load = instruction(encode(Op::ldarx, {6, 4, 5})), store = instruction(encode(Op::stdcx_rc, {6, 4, 5})), short_store = instruction(encode(Op::stwcx_rc, {6, 4, 5}));
        c.r4.u64 = 0;
        c.r5.u64 = at;
        c.xer.so = 0;
        set_word(at, first);
        set_word(at + 4, second);
        call(load);
        CHECK_EQ(c.r6.u64, uint64_t(first) << 32 | second);
        c.r6.u64 = uint64_t(second) << 32 | first;
        call(store);
        CHECK_EQ(c.cr0.get(), 2u);
        CHECK(word_at(at) == second && word_at(at + 4) == first);
        call(load);
        set_word(at + 4, 0x77);                                         // the other half of what was reserved
        call(store);
        CHECK_EQ(c.cr0.get(), 0u);
        CHECK(word_at(at) == second && word_at(at + 4) == 0x77);
        call(load);
        call(short_store);                                              // of another width than the load
        CHECK_EQ(c.cr0.get(), 0u);
        CHECK_EQ(word_at(at), second);
    }
    // A bridge may decide by itself.
    static Access asked;
    PPCHooks<PPCContext> hooks = g_hooks;
    hooks.store_conditional = [](PPCContext&, uint8_t*, uint32_t address, uint64_t v, uint32_t n) { asked = {address, n, v, true}; return false; };
    ppc_clear(c, *g_table, hooks);
    c.r5.u64 = at;
    call(instruction(encode(Op::lwarx, {6, 0, 5})));
    c.r6.u64 = 0xFFFFFFFF00000009ull;
    call(instruction(encode(Op::stwcx_rc, {6, 0, 5})));
    CHECK(asked == (Access{at, 4, 9, true}));
    CHECK_EQ(c.cr0.get(), 0u);
}

TEST_CASE(reservations_between_threads) {
    constexpr uint32_t at = kData + 0x80, kThreads = 4, kTimes = 20000;
    set_word(at, 0);
    std::vector<std::thread> threads;
    for (uint32_t n = 0; n < kThreads; ++n)
        threads.emplace_back([&] {
            const auto c = std::make_unique<PPCContext>();
            ppc_clear(*c, *g_table, g_hooks);
            for (uint32_t k = 0; k < kTimes; ++k) { c->r4.u64 = at; ppc_call(*c, base, kIncrement); }
        });
    for (std::thread& t : threads) t.join();
    CHECK_EQ(word_at(at), kThreads * kTimes);
}
}  // namespace

int main(int argc, char** argv) {
    Program program;
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    ArenaConfig config;
    config.alloc_begin = 0x20000000;
    config.alloc_end = 0x70000000;
    const std::unique_ptr<ArenaMemory> memory = ArenaMemory::create(config);
    CHECK(memory != nullptr);
    if (!memory) return 1;
    base = memory->base();
    CHECK_EQ(place(*memory, program), NUE_OK);
    for (const uint32_t page : {0u, uint32_t(kLowAddress), kData, kLast, uint32_t(kHighAddress) & ~(kPage - 1), kDevice}) {
        if (!slow(page)) CHECK_EQ(memory->commit(page, kPage, kPageReadWrite), NUE_OK);
        make_page(page);
    }
    PPCFunctionTable table(ppc_miss(static_cast<PPCContext*>(nullptr)));
    ppc_add_module(table, guest_module);
    g_table = &table;
    g_hooks = PPCHooks<PPCContext>::defaults();
    g_hooks.load = &device_load;
    g_hooks.store = &device_store;
    RUN(against_the_model);
    RUN(reservations);
    RUN(reservations_between_threads);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
