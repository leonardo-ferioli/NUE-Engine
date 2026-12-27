// Runs the ARMv6 through the whole tool. arithmetic: every instruction that computes, over all inputs of the second model. exclusive, counting: ldrex and strex, one at a time
// and from two threads of the host. state: hints, cps, srs, rfe. exceptions: an interrupt that comes and goes, and a routine of a library.
#include "a32/media/model.hpp"
#include "armv6.h"

#include "nue_legacy/arm/a32/media.h"
#include "nue_legacy/guest_memory.hpp"
#include "nue_test.h"

#include <atomic>
#include <thread>

using namespace nue::legacy;
using namespace nue::legacy::arm;
using media_test::kCases;
using media_test::Line;
using media_test::State;

namespace {

constexpr uint32_t kData = 0x00200000, kStack = kData + 0x8000, kHome = kA32HostKey;
struct Stopped { int times = 0; A32Stop why = A32Stop::NoFunction; uint32_t address = 0, what = 0; } g_stopped;
int g_polls, g_changes, g_returns;
std::atomic<int> g_strange_writes;
uint32_t g_poll_at;

struct Machine {
    Program program;
    A32Code code;
    A32Host host = a32_default_host();
    A32Core core{host};
    A32Context& c = core.c;
    std::unique_ptr<ArenaMemory> arena;
    uint8_t* base = nullptr;

    bool open(const std::filesystem::path& folder) {
        std::string error;
        CHECK(load(folder / "armv6", program, &error));
        CHECK_EQ(armv6_module.code_hash, code_hash(program));
        code.attach(armv6_module);
        host.stop = [](A32Context& g, A32Stop why, uint32_t address, uint32_t what) { g_stopped = {g_stopped.times + 1, why, address, what}; a32_leave(g); };
        host.poll = [](A32Context& g, uint8_t*) { ++g_polls; g_poll_at = g.r[15]; g.budget = INT32_MAX; };
        host.status_changed = [](A32Context& g) { ++g_changes; g.budget = 0; };                     // as a console does that has an interrupt waiting
        host.exception_return = [](A32Context&, uint8_t*) { ++g_returns; };
        host.coprocessor_write = [](A32Context&, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t) { if (!a32_barrier(cp, op1, crn, crm, op2)) ++g_strange_writes; };
        ArenaConfig config;
        config.arena_size = 0x40000000;
        config.alloc_begin = 0x20000000;
        config.alloc_end = 0x30000000;
        arena = ArenaMemory::create(config);
        CHECK(arena && arena->commit(kData, 0x10000, kPageReadWrite) == NUE_OK);
        if (!arena) return false;
        base = arena->base();
        ready(c);
        return true;
    }
    void ready(A32Context& g) {
        g.code = &code;
        g.r[13] = kStack;
        g.r[14] = kHome;
    }
    uint32_t key(const std::string& name) const {
        for (const nue::legacy::arm::Function& f : program.functions) if (f.name == name) return uint32_t(f.address);
        std::printf("  no function %s\n", name.c_str());
        CHECK(false);
        return 0;
    }
    uint32_t instruction(const char* text, bool thumb = false) const {                              // the function that is this instruction and a return
        for (size_t n = 0; n < std::size(kCases); ++n) if (kCases[n].thumb == thumb && !std::strcmp(kCases[n].text, text)) return key("case_" + std::to_string(n));
        std::printf("  no case %s\n", text);
        CHECK(false);
        return 0;
    }
    bool run(uint32_t at, uint32_t until = kHome) { return a32_run(c, base, at, until) && c.depth == 0 && !c.leaving; }
    bool run(const char* text, bool thumb = false) { return run(instruction(text, thumb)); }
    template <class T> T at(uint32_t address) { T v; std::memcpy(&v, base + address, sizeof v); return v; }
    template <class T> void put(uint32_t address, T v) { std::memcpy(base + address, &v, sizeof v); }
};

void arithmetic(Machine& m) {
    A32Context& c = m.c;
    size_t count = 0;
    for (size_t n = 0; n < std::size(kCases); ++n) {
        const media_test::Row& row = kCases[n];
        if (!Line(row.text).arithmetic()) continue;
        ++count;
        const uint32_t key = m.key("case_" + std::to_string(n));
        bool disturbed = false;
        const int bad = media_test::wrong(row.text, [&](State& s) {
            for (uint32_t k = 0; k < 13; ++k) c.r[k] = k < 4 ? s.r[k] : 0x10101010 * k;
            c.r[14] = kHome;
            c.q = s.q;
            c.ge = s.ge;
            c.z = s.z;
            c.n = c.v = 0;
            c.c = 1;
            const bool good = m.run(key);
            for (uint32_t k = 0; k < 4; ++k) s.r[k] = c.r[k];
            s.q = c.q;
            s.ge = c.ge;
            disturbed |= !good || c.z != uint32_t(s.z) || c.n || c.v || c.c != 1 || c.r[13] != kStack || c.r[14] != kHome;
            for (uint32_t k = 4; k < 13; ++k) disturbed |= c.r[k] != 0x10101010 * k;
        });
        CHECK_EQ(bad, 0);
        if (disturbed) std::printf("  %s changes something else\n", row.text);
        CHECK(!disturbed);
    }
    std::printf("%zu instructions over %zu inputs each\n", count, media_test::inputs().size());
    CHECK(count > 150);
}

// One size: the instructions by their texts, the bytes that a store writes, and the register that a load fills.
void one_size(Machine& m, const char* load, const char* store, uint32_t bytes) {
    A32Context& c = m.c;
    const uint32_t loads = m.instruction(load), stores = m.instruction(store);
    const auto do_load = [&](uint32_t address) { c.r[1] = address; CHECK(m.run(loads)); };
    const auto do_store = [&](uint32_t address) { c.r[1] = address; c.r[2] = 0xA5A6A7A8; c.r[3] = 0xB5B6B7B8; CHECK(m.run(stores)); return c.r[0]; };
    const auto fresh = [&] { for (uint32_t k = 0; k < 32; ++k) m.put(kData + k, uint8_t(0x80 + k)); };
    const auto written = [&](uint32_t from) {                       // are the bytes from there the stored ones, and all others as they were?
        static constexpr uint8_t kStored[] = {0xA8, 0xA7, 0xA6, 0xA5, 0xB8, 0xB7, 0xB6, 0xB5};
        for (uint32_t k = 0; k < 32; ++k) if (m.at<uint8_t>(kData + k) != (k >= from && k < from + bytes ? kStored[k - from] : 0x80 + k)) return false;
        return true;
    };
    constexpr uint32_t kNowhereYet = 64;
    fresh();
    CHECK_EQ(do_store(kData + 8), 1u);                              // no load before
    do_load(kData + 8);
    if (bytes == 8) CHECK(c.r[4] == 0x8B8A8988 && c.r[5] == 0x8F8E8D8C);
    else CHECK_EQ(c.r[0], bytes == 4 ? 0x8B8A8988 : bytes == 2 ? 0x8988u : 0x88u);
    CHECK(written(kNowhereYet));
    CHECK_EQ(do_store(kData + 8), 0u);
    CHECK(written(8));
    CHECK_EQ(do_store(kData + 8), 1u);                              // once only
    fresh();
    do_load(kData + 8);
    CHECK(m.run("clrex"));
    CHECK_EQ(do_store(kData + 8), 1u);
    do_load(kData + 8);
    CHECK_EQ(do_store(kData + 16), 1u);                             // elsewhere
    do_load(kData + 8);
    m.put(kData + 8 + bytes - 1, uint8_t(1));                       // somebody else was there
    CHECK_EQ(do_store(kData + 8), 1u);
    CHECK_EQ(m.at<uint8_t>(kData + 8 + bytes - 1), 1u);
    fresh();
    for (const uint32_t key : {loads, stores}) {                    // an address that is no multiple of the size stops, with the instruction's place and the address
        if (bytes == 1) break;
        g_stopped = {};
        c.r[1] = kData + 8 + bytes / 2;
        CHECK(!a32_run(c, m.base, key, kHome));
        a32_stay(c);
        CHECK(g_stopped.times == 1 && g_stopped.why == A32Stop::BadAlignment && g_stopped.address == key && g_stopped.what == kData + 8 + bytes / 2);
    }
    CHECK(written(kNowhereYet));
}
void exclusive(Machine& m) {
    one_size(m, "ldrex r0, [r1]", "strex r0, r2, [r1]", 4);
    one_size(m, "ldrexb r0, [r1]", "strexb r0, r2, [r1]", 1);
    one_size(m, "ldrexh r0, [r1]", "strexh r0, r2, [r1]", 2);
    one_size(m, "ldrexd r4, r5, [r1]", "strexd r0, r2, r3, [r1]", 8);
}

void counting(Machine& m) {
    A32Core other(m.host);
    m.ready(other.c);
    constexpr uint32_t kTimes = 1000000;
    m.host.poll = [](A32Context& g, uint8_t*) { g.budget = INT32_MAX; std::this_thread::yield(); };                                    // who waits in wfe lets the other one run
    const auto together = [&](const char* name, std::initializer_list<uint32_t> arguments) {
        const uint32_t key = m.key(name);
        std::atomic<int> here{0};
        const auto count = [&](A32Context& c) {
            for (++here; here < 2;) {}                              // both begin at the same moment
            a32_call(c, m.base, key, arguments);
        };
        std::thread second([&] { count(other.c); });
        count(m.c);
        second.join();
    };
    for (uint32_t k = 0; k < 8; ++k) m.put(kData + 4 * k, 0u);
    together("count_word", {kData, kTimes});
    together("count_byte", {kData + 4, kTimes});
    together("count_half", {kData + 10, kTimes});
    m.put(kData + 16, 0xFFFFFFFFu);                                 // the carry goes into the upper word on the way
    together("count_pair", {kData + 16, kTimes});
    CHECK_EQ(m.at<uint32_t>(kData), 2 * kTimes);
    CHECK_EQ(m.at<uint32_t>(kData + 4), 2 * kTimes % 0x100);
    CHECK_EQ(m.at<uint32_t>(kData + 8), (2 * kTimes % 0x10000) << 16);
    CHECK_EQ(m.at<uint64_t>(kData + 16), 0xFFFFFFFFull + 2 * kTimes);
    CHECK_EQ(m.at<uint32_t>(kData + 12), 0u);
    together("locked", {kData + 24, kData + 28, 50000});
    CHECK_EQ(m.at<uint32_t>(kData + 24), 0u);
    CHECK_EQ(m.at<uint32_t>(kData + 28), 100000u);
    together("guarded", {kData + 24, kData + 28, 50000});
    CHECK_EQ(m.at<uint32_t>(kData + 24), 0u);
    CHECK_EQ(m.at<uint32_t>(kData + 28), 200000u);
    CHECK_EQ(g_strange_writes.load(), 0);
}

// Into a mode, with a stack of its own and the way home. The registers of the mode before go into their bank.
void enter(A32Context& c, uint32_t mode) {
    if ((c.mode & kModeBits) == kModeUser) c.mode = kModeSystem;    // the same registers, and nobody gets out of user mode by himself
    a32_set_status(c, mode, 1);
    c.r[13] = kStack + 0x100 * (mode & 15);
    c.r[14] = kHome;
    c.budget = INT32_MAX;
}
void state(Machine& m) {
    A32Context& c = m.c;
    // ---- hints: time is up, and the next safe point lets others run
    for (const char* const hint : {"yield", "wfe", "wfi"}) {
        c.budget = 1000;
        CHECK(m.run(hint));
        CHECK_EQ(c.budget, 0);
    }
    c.budget = 1000;
    CHECK(m.run("sev"));
    CHECK(m.run("setend le"));
    CHECK(m.run("setend le", true));
    CHECK_EQ(c.budget, 1000);
    c.budget = INT32_MAX;
    static uint8_t* flag;
    flag = m.base + kData;
    m.put(kData, 0u);
    m.host.poll = [](A32Context& g, uint8_t*) { g.budget = INT32_MAX; if (++g_polls == 3) *flag = 1; };
    g_polls = 0;
    a32_call(c, m.base, m.key("wait"), {kData});
    CHECK_EQ(g_polls, 3);                                           // each time round, and not after 2,000 million of them
    m.put(kData, 7u);                                               // somebody else has the lock, and gives it back in the third round
    m.host.poll = [](A32Context& g, uint8_t*) { g.budget = INT32_MAX; if (++g_polls == 3) *flag = 0; };
    g_polls = 0;
    a32_call(c, m.base, m.key("lock"), {kData, 5});
    CHECK_EQ(g_polls, 3);
    CHECK_EQ(m.at<uint32_t>(kData), 5u);
    a32_call(c, m.base, m.key("unlock"), {kData});
    CHECK_EQ(m.at<uint32_t>(kData), 0u);

    // ---- cps: in user mode nothing, elsewhere the mode and the masks, with r13 and r14 of the mode
    enter(c, kModeUser);
    g_changes = 0;
    for (const char* const text : {"cpsid if", "cps #0x13", "cpsid i, #0x13"}) CHECK(m.run(text));
    CHECK_EQ(c.mode, uint32_t(kModeUser));
    CHECK_EQ(g_changes, 0);
    m.host.poll = [](A32Context& g, uint8_t*) { ++g_polls; g_poll_at = g.r[15]; g.budget = INT32_MAX; };
    const struct { const char* text; bool thumb; uint32_t before, after; } kChanges[] = {
        {"cpsid i", false, kModeSystem, kModeSystem | kIrqOff}, {"cpsie i", false, kModeSystem | kIrqOff | kFiqOff, kModeSystem | kFiqOff},
        {"cpsid if", false, kModeSystem, kModeSystem | kIrqOff | kFiqOff}, {"cpsie if", false, kModeSystem | kIrqOff | kFiqOff, kModeSystem},
        {"cpsid i", true, kModeSystem | kFiqOff, kModeSystem | kIrqOff | kFiqOff}, {"cpsie i", true, kModeSystem | kIrqOff, kModeSystem},
        {"cpsid if", true, kModeSystem, kModeSystem | kIrqOff | kFiqOff}, {"cpsie if", true, kModeSystem | kIrqOff | kFiqOff, kModeSystem},
        {"cps #0x13", false, kModeSystem | kFiqOff, kModeSupervisor | kFiqOff}, {"cpsid i, #0x13", false, kModeSystem, kModeSupervisor | kIrqOff},
    };
    for (const auto& k : kChanges) {
        enter(c, kModeSupervisor);
        const uint32_t supervisor = c.r[13];
        enter(c, k.before);
        const uint32_t before = c.r[13], key = m.instruction(k.text, k.thumb);
        g_polls = 0;
        CHECK(m.run(key));
        if (c.mode != k.after) std::printf("  %s: %x\n", k.text, c.mode);
        CHECK_EQ(c.mode, k.after);
        CHECK_EQ(c.r[13], (k.after & kModeBits) == kModeSupervisor ? supervisor : before);
        CHECK(g_polls == 1 && g_poll_at == key + (k.thumb ? 2 : 4));                                // an interrupt that waited comes at once
    }

    // ---- srs: r14 and the saved status register onto the stack of another mode, or of this one
    const struct { const char* text; uint32_t mode, running; int32_t at, moves; } kStores[] = {
        {"srsia sp, #0x13", kModeSupervisor, kModeIrq, 0, 0}, {"srsdb sp!, #0x13", kModeSupervisor, kModeIrq, -8, -8}, {"srsda sp, #0x13", kModeSupervisor, kModeIrq, -4, 0},
        {"srsdb sp!, #0x13", kModeSupervisor, kModeSupervisor, -8, -8}, {"srsib sp!, #0x12", kModeIrq, kModeIrq, 4, 8}, {"srsib sp!, #0x12", kModeIrq, kModeAbort, 4, 8},
        {"srsia sp, #0x1F", kModeSystem, kModeSupervisor, 0, 0},
    };
    for (const auto& k : kStores) {
        enter(c, k.mode);
        const uint32_t sp = c.r[13];
        for (uint32_t w = 0; w < 8; ++w) m.put(sp - 16 + 4 * w, 0x01010101 * w);
        enter(c, k.running);
        const uint32_t own = c.r[13];
        a32_set_saved_status(c, 0x6A0500D3, 15);
        CHECK(m.run(k.text));
        for (uint32_t w = 0; w < 8; ++w) {
            const int32_t place = int32_t(4 * w) - 16;
            const uint32_t want = place == k.at ? kHome : place == k.at + 4 ? 0x6A0500D3 : 0x01010101 * w, got = m.at<uint32_t>(sp + uint32_t(place));
            if (got != want) std::printf("  %s: %08x at %d, and not %08x\n", k.text, got, place, want);
            CHECK_EQ(got, want);
        }
        CHECK_EQ(c.mode, k.running);
        if (k.running != k.mode) CHECK_EQ(c.r[13], own);
        a32_set_status(c, k.mode, 1);
        CHECK_EQ(c.r[13], sp + uint32_t(k.moves));
    }

    // ---- rfe: pc and the status register from two words
    const struct { const char* text; int32_t at, moves; int base; } kLoads[] = {{"rfeia sp!", 0, 8, 13}, {"rfeda r1", -4, 0, 1}, {"rfedb r1!", -8, -8, 1}, {"rfeib r1", 4, 0, 1}};
    for (const auto& k : kLoads) {
        for (const bool thumb : {false, true}) {
            enter(c, kModeSystem);
            const uint32_t user_sp = c.r[13];
            enter(c, kModeSupervisor);
            c.r[1] = kData + 0x40;
            const uint32_t from = c.r[k.base];
            m.put(from + uint32_t(k.at), kHome);
            m.put(from + uint32_t(k.at) + 4, 0xA80B0000u | kFiqOff | kModeSystem | (thumb ? 0x20u : 0u));
            c.n = c.c = c.q = c.ge = 0;
            c.z = c.v = 1;
            g_returns = 0;
            CHECK(m.run(m.instruction(k.text), thumb ? kHome | 1 : kHome));
            CHECK_EQ(c.mode, uint32_t(kModeSystem) | kFiqOff);
            CHECK(c.n == 1 && c.z == 0 && c.c == 1 && c.v == 0 && c.q == 1 && c.ge == 11);
            CHECK_EQ(c.r[15], thumb ? kHome | 1 : kHome);
            CHECK_EQ(g_returns, 1);
            CHECK_EQ(c.r[13], user_sp);
            if (k.base == 1) CHECK_EQ(c.r[1], from + uint32_t(k.moves));
            a32_set_status(c, kModeSupervisor, 1);
            if (k.base == 13) CHECK_EQ(c.r[13], from + uint32_t(k.moves));
        }
    }
    enter(c, kModeUser);                                            // in user mode the mode stays, whatever the word says
    m.put(kData + 0x44, kHome);
    m.put(kData + 0x48, 0x40000000u | kModeSupervisor);
    c.r[1] = kData + 0x40;
    CHECK(m.run("rfeib r1"));
    CHECK(c.mode == kModeUser && c.z == 1 && c.n == 0);
    enter(c, kModeSystem);
}

void exceptions(Machine& m) {
    A32Context& c = m.c;
    for (const bool thumb : {false, true}) {
        enter(c, kModeSupervisor);
        const uint32_t supervisor = c.r[13];
        enter(c, kModeIrq);
        const uint32_t irq = c.r[13];
        enter(c, kModeSystem);
        m.put(kData, 0xFFFFFFFFu);
        uint32_t before[15];
        for (uint32_t n = 0; n < 13; ++n) c.r[n] = 0x11111111 * (n + 1);
        c.r[14] = 0x1234;
        for (uint32_t n = 0; n < 15; ++n) before[n] = c.r[n];
        c.n = 1; c.z = 0; c.c = 0; c.v = 1; c.q = 1; c.ge = 6;
        const uint32_t status = a32_status(c, thumb);
        a32_enter_exception(c, kModeIrq, kHome + 4, thumb);         // as the console does when an interrupt comes: r14 is 4 further than the place to go back to
        CHECK(m.run(m.key("handler"), thumb ? kHome | 1 : kHome));
        CHECK_EQ(m.at<uint32_t>(kData), 0u);                        // the handler was there
        for (uint32_t n = 0; n < 15; ++n) CHECK_EQ(c.r[n], before[n]);
        CHECK_EQ(a32_status(c, thumb), status);
        a32_set_status(c, kModeSupervisor, 1);
        CHECK_EQ(c.r[13], supervisor);
        a32_set_status(c, kModeIrq, 1);
        CHECK_EQ(c.r[13], irq);
    }
    enter(c, kModeUser);
    for (uint32_t n = 0; n < 40; ++n) {
        std::memset(m.base + kData, 0xFF, 64);
        for (uint32_t k = 0; k < n; ++k) m.put(kData + k, uint8_t(k % 3 ? 0x80 : 1));
        m.put(kData + n, uint8_t(0));
        CHECK_EQ(a32_call(c, m.base, m.key("length"), {kData}), n);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string which = argv[2];
    Machine m;
    if (!m.open(argv[1])) return 1;
    if (which == "arithmetic") arithmetic(m);
    else if (which == "exclusive") exclusive(m);
    else if (which == "counting") counting(m);
    else if (which == "state") state(m);
    else exceptions(m);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
