// The random guest, recompiled, beside armajitto's interpreter: every function on eight states of the registers, with a memory for each of the two. After each run the
// registers, the banks and the status registers have to be the same, and after each function the memory.
//
//   run <folder> [planted]     planted: code with an error in it (suites/a32/plant.hpp). It ends with 1 when that shows, and with 0 when nothing does or something else is wrong
#include "a32/random/program.hpp"
#include "suites/a32/oracle/oracle.hpp"

#include "nue_test.h"

#include <algorithm>
#include <filesystem>
#include <map>

#define SUITE_TEXT(x) #x
#define SUITE_HEADER(x) SUITE_TEXT(x.h)
#define SUITE_JOIN(a, b) a##b
#define SUITE_MODULE(x) SUITE_JOIN(x, _module)
#include SUITE_HEADER(RANDOM_PROGRAM)                       // random4 or random5

using namespace nue::legacy::arm;
using namespace random_guest;
using arm_suite::State;

static constexpr uint32_t kStates = 8, kEdges[] = {0, 1, 2, 31, 32, 33, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFE, 0xFFFFFFFF};

// The interpreter's memory: the code, which nobody writes, and the data. What a run changed can be taken back.
class Journal final : public arm_suite::Memory {
public:
    Journal(const std::vector<uint8_t>& code, std::vector<uint8_t> data) : data(std::move(data)), code_(code) {}
    uint32_t fetch(uint32_t address, uint32_t bytes) override { uint32_t v = 0; read(address & ~(bytes - 1), bytes, v); return v; }
    bool read(uint32_t address, uint32_t bytes, uint32_t& value) override {
        const std::vector<uint8_t>& from = address >= kData ? data : code_;
        const uint32_t at = address - (address >= kData ? kData : kCode);
        value = 0;
        if (at >= from.size() || from.size() - at < bytes) return false;
        std::memcpy(&value, from.data() + at, bytes);
        return true;
    }
    bool write(uint32_t address, uint32_t bytes, uint32_t value) override {
        const uint32_t at = address - kData;
        if (at >= kDataBytes) return false;
        uint32_t old = 0;
        std::memcpy(&old, data.data() + at, bytes);
        changes_.push_back({at, bytes, old});
        std::memcpy(data.data() + at, &value, bytes);
        return true;
    }
    void begin() { changes_.clear(); }
    void undo() {
        for (size_t n = changes_.size(); n--;) std::memcpy(data.data() + changes_[n].at, &changes_[n].old, changes_[n].bytes);
        changes_.clear();
    }
    std::vector<uint8_t> data;
private:
    struct Change { uint32_t at, bytes, old; };
    const std::vector<uint8_t>& code_;
    std::vector<Change> changes_;
};

static uint32_t any_number(Random& r) {
    const uint32_t kind = r.below(10);
    if (kind < 3) return r.bits(32);
    if (kind < 5) return r.below(33) - 16;
    return kind < 7 ? kEdges[r.below(uint32_t(std::size(kEdges)))] : r.bits(16);
}
static State any_state(Random& r, const Tested& t, bool v5) {
    State s{};
    for (uint32_t n = 0; n < 15; ++n) s.r[n] = any_number(r);
    for (uint32_t* bank : {s.fiq, s.svc, s.abt, s.irq, s.und}) for (uint32_t n = 0; n < (bank == s.fiq ? 7u : 2u); ++n) bank[n] = r.bits(32);
    for (uint32_t n = 0; n < 15; ++n) {
        if (t.small >> n & 1) s.r[n] = t.aligned ? 4 * (1 + r.below(3)) : 1 + r.below(11);
        if (t.bases >> n & 1) {
            s.r[n] = kData + 0x1000 + r.below(kDataBytes - 0x2000);
            if (n == 13 || t.aligned || r.percent(70)) s.r[n] &= ~3u;
        }
    }
    s.r[14] = kA32HostKey;
    s.r[15] = t.key & ~1u;
    const uint32_t mode = t.any_mode && r.percent(25) ? kModeUser : kModeSystem;
    s.cpsr = r.bits(4) << 28 | (v5 ? r.bits(1) << 27 : 0) | mode | (t.key & 1 ? arm_suite::kThumbBit : 0);
    return s;
}

struct Machine {
    std::vector<uint8_t> code, data;
    std::vector<uint8_t*> loads = std::vector<uint8_t*>(kA32Pages), stores = std::vector<uint8_t*>(kA32Pages);
    A32Code functions;
    A32Host host = a32_default_host();
    std::unique_ptr<arm_suite::Oracle> coprocessor;         // the registers of coprocessor 15 are armajitto's on both sides: what is tested is what the guest asks of them
    std::string wrong;
    A32Core core{host};

    Machine(const A32Module& module, std::vector<uint8_t> bytes, std::vector<uint8_t> start, std::unique_ptr<arm_suite::Oracle> cp15)
        : code(std::move(bytes)), data(std::move(start)), coprocessor(std::move(cp15)) {
        code.resize((code.size() + kA32PageBytes - 1) / kA32PageBytes * kA32PageBytes);
        for (uint32_t at = 0; at < code.size(); at += kA32PageBytes) loads[(kCode + at) >> kA32PageShift] = code.data() + at;
        for (uint32_t at = 0; at < kDataBytes; at += kA32PageBytes) loads[(kData + at) >> kA32PageShift] = stores[(kData + at) >> kA32PageShift] = data.data() + at;
        functions.attach(module);
        A32Context& c = core.c;
        c.read_pages = loads.data();
        c.write_pages = stores.data();
        c.code = &functions;
        c.user = this;
        host.read = [](A32Context& g, uint32_t address, uint32_t bytes) -> uint32_t { of(g).say("a load of %u bytes at %08x", bytes, address); return 0; };
        host.write = [](A32Context& g, uint32_t address, uint32_t, uint32_t bytes) { of(g).say("a store of %u bytes at %08x", bytes, address); };
        host.coprocessor_read = [](A32Context& g, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) -> uint32_t {
            return cp == 15 && op1 == 0 ? of(g).coprocessor->coprocessor_read(crn << 8 | crm << 4 | op2) : 0;
        };
        host.coprocessor_write = [](A32Context& g, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t v) {
            if (cp == 15 && op1 == 0) of(g).coprocessor->coprocessor_write(crn << 8 | crm << 4 | op2, v);
        };
        host.stop = [](A32Context& g, A32Stop why, uint32_t address, uint32_t what) { of(g).say(a32_stop_name(why), 0, 0); of(g).say(" %08x (%x)", address, what); a32_leave(g); };
        host.miss = [](A32Context& g, uint8_t*, uint32_t key) { of(g).say("no function at %08x (from %08x)", key, g.r[14]); a32_leave(g); };
    }
    static Machine& of(A32Context& c) { return *static_cast<Machine*>(c.user); }
    void say(const char* format, uint32_t a, uint32_t b) {
        char text[128];
        std::snprintf(text, sizeof text, format, a, b);
        wrong += text;
    }
    bool run(State& s, uint32_t key) {
        wrong.clear();
        arm_suite::put(core.c, s);
        const bool arrived = a32_run(core.c, nullptr, key, kA32HostKey);
        a32_stay(core.c);
        s = arm_suite::get(core.c);
        if (!arrived && wrong.empty()) wrong = "it did not come back";
        if (core.c.depth) wrong += "a call that still waits";
        core.c.depth = 0;
        return wrong.empty();
    }
};

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const bool planted = argc == 3;
    const A32Module& module = SUITE_MODULE(RANDOM_PROGRAM);
    const bool v5 = module.isa == Isa::V5TE;
    Program program;
    std::string error;
    Guest guest = make(module.isa);
    // The recompiled code is of the guest that this program makes: both come from the same source and the same numbers.
    CHECK(load(std::filesystem::path(argv[1]) / module.name, program, &error));
    CHECK_EQ(module.code_hash, code_hash(program));
    CHECK(program.segments.size() == 1 && program.segments[0].bytes == guest.code);
    if (nue_test::failures()) return planted ? 0 : 1;

    const std::vector<uint8_t> data = make_data();
    Journal memory(guest.code, data);
    const std::unique_ptr<arm_suite::Oracle> oracle = arm_suite::interpreter(module.isa, memory);
    Machine machine(module, guest.code, data, arm_suite::interpreter(module.isa, memory));

    struct Count { uint32_t functions = 0, runs = 0, wrong = 0, dropped = 0, idle = 0; };
    std::map<std::string, Count> kinds;
    Random random(module.isa == Isa::V4T ? 41 : 51);
    const arm_suite::Counts counts{v5 ? 0xF80000DFu : 0xF00000DFu, 0xF00000DF};     // Q is of the ARMv5
    uint32_t reports = 0;
    for (const Tested& t : guest.functions) {
        Count& count = kinds[t.kind];
        ++count.functions;
        uint32_t runs = 0;
        for (uint32_t n = 0; n < kStates; ++n) {
            const State before = any_state(random, t, v5);
            State wanted = before, is = before;
            memory.begin();
            // A state that leads the function out of the data says nothing: it is dropped before the recompiled code sees it.
            if (!oracle->run(wanted, kA32HostKey, 10000)) { memory.undo(); ++count.dropped; continue; }
            ++runs;
            machine.run(is, t.key);
            std::string text = difference(is, wanted, counts);
            if (!machine.wrong.empty()) text += (text.empty() ? "" : ", ") + machine.wrong;
            if (text.empty()) continue;
            ++count.wrong;
            if (++reports > 40) continue;
            std::printf("  %08x %s: %s\n     from", t.key, t.text.c_str(), text.c_str());
            for (uint32_t r = 0; r < 15; ++r) std::printf(" %x", before.r[r]);
            std::printf(", cpsr %08x\n", before.cpsr);
        }
        count.runs += runs;
        count.idle += !runs;
        if (machine.data != memory.data) {
            ++count.wrong;
            const auto at = std::mismatch(machine.data.begin(), machine.data.end(), memory.data.begin());
            if (++reports <= 40) std::printf("  %08x %s: the byte at %08x is %02x, not %02x\n", t.key, t.text.c_str(), kData + uint32_t(at.first - machine.data.begin()), *at.first, *at.second);
            std::copy(memory.data.begin(), memory.data.end(), machine.data.begin());        // where they are: the pages point there
        }
    }

    Count all;
    for (const auto& [kind, k] : kinds) {
        std::printf("%-34s %4u functions, %5u runs, %u wrong (%u states led out of the data, %u functions with nothing else)\n", kind.c_str(), k.functions, k.runs, k.wrong, k.dropped, k.idle);
        all = {all.functions + k.functions, all.runs + k.runs, all.wrong + k.wrong, all.dropped + k.dropped, all.idle + k.idle};
    }
    std::printf("%s: %u functions, %u runs, %u wrong, %u dropped\n", module.name, all.functions, all.runs, all.wrong, all.dropped);
    // How many there are, so that nobody loses some without seeing it: whoever changes what program.cpp draws writes the new numbers here.
    CHECK_EQ(all.functions, v5 ? 3933u : 3671u);
    CHECK_EQ(all.runs, v5 ? 31311u : 29220u);
    CHECK_EQ(all.idle, v5 ? 8u : 7u);
    if (planted) {
        const bool shows = all.wrong && !nue_test::failures();
        std::printf(shows ? "the error shows\n" : "nobody noticed the error\n");
        return shows ? 1 : 0;                                                                // the test is one that has to fail
    }
    CHECK_EQ(all.wrong, 0u);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
