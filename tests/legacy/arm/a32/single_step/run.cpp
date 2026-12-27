// Recompiled instructions against what was recorded of them: the state is loaded, the function called, and every register, both status registers and all that goes over the bus
// is compared. The memory is the recording: the pages are empty, so each access reaches host->read or host->write as a register of a console would, through all of memory.h.
//
//   run <cases.bin> recompiled     the emitter
//   run <cases.bin> oracle         armajitto's interpreter with the corrections of suites/a32/oracle/oracle.cpp: the judge of a32/random is judged here
//   run <cases.bin> planted        code with an error in it (suites/a32/plant.hpp). It ends with 1 when that shows, and with 0 when nothing does or something else is wrong
#include "a32/single_step/cases.hpp"
#include "suites/a32/oracle/oracle.hpp"

#include "nue_test.h"

#include <map>

using namespace nue::legacy::arm;
using namespace single_step;

extern const A32Function kFunctions[];                      // table.cpp, which generate.cpp wrote
extern const size_t kFunctionCount;

// The loads and stores of a case, in their order.
struct Bus {
    const Case* k = nullptr;
    size_t at = 0;
    std::string wrong;

    void begin(const Case& c) { k = &c; at = 0; wrong.clear(); }
    void say(const char* format, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        char text[128];
        std::snprintf(text, sizeof text, format, a, b, c, d);
        wrong += (wrong.empty() ? "" : ", ") + std::string(text);
    }
    uint32_t read(uint32_t address, uint32_t bytes) {
        if (at == k->transfers.size()) { say("a load too many: %u bytes at %08x", bytes, address, 0, 0); return 0; }
        const Transfer& t = k->transfers[at++];
        if (t.kind != 1 || t.bytes != bytes || (t.address & ~(bytes - 1)) != address) say("a load of %u bytes at %08x where the processor has %u at %08x", bytes, address, t.bytes, t.address);
        return t.data;
    }
    void write(uint32_t address, uint32_t bytes, uint32_t value) {
        if (at == k->transfers.size()) { say("a store too many: %u bytes at %08x", bytes, address, 0, 0); return; }
        const Transfer& t = k->transfers[at++];
        if (t.kind != 2 || t.bytes != bytes || (t.address & ~(bytes - 1)) != address) say("a store of %u bytes at %08x where the processor has %u at %08x", bytes, address, t.bytes, t.address);
        const uint32_t cut = bytes == 4 ? ~0u : (1u << (8 * bytes)) - 1;
        if ((t.data & cut) != (value & cut)) say("stores %08x and not %08x", value & cut, t.data & cut, 0, 0);
    }
    void end() { if (wrong.empty() && at != k->transfers.size()) say("%u of %u accesses", uint32_t(at), uint32_t(k->transfers.size()), 0, 0); }
};
static Bus g_bus;

// C after a multiplication is a value that ARM calls meaningless: recorded is what one implementation leaves. The bits of the status register below the flags cannot be
// set on the processor, and the recording has them; of a saved status register it has the highest bit of the mode wrong. ares leaves the same three out.
static arm_suite::Counts counts(const Case& k) {
    const uint32_t w = k.word;
    const bool multiplies = arm_suite::thumb(k.before) ? (w & 0xFFC0) == 0x4340 : (w & 0x0F0000F0) == 0x00000090;
    const uint32_t cpsr = multiplies ? 0xD00000FF : 0xF00000FF;
    return {cpsr, cpsr & ~0x10u};
}

static bool condition(const A32Context& c, uint32_t cond) {
    const bool all[] = {c.z != 0, !c.z, c.c != 0, !c.c, c.n != 0, !c.n, c.v != 0, !c.v, c.c && !c.z, !c.c || c.z, c.n == c.v, c.n != c.v, !c.z && c.n == c.v, c.z || c.n != c.v, true, false};
    return all[cond];
}

// A machine that has the processor's exceptions and nothing else. A jump ends the case where it goes.
static const A32Host& machine() {
    static const A32Host host = [] {
        A32Host h = a32_default_host();
        h.svc = [](A32Context& c, uint8_t*, uint32_t) {
            const uint32_t next = c.r[15];
            a32_enter_exception(c, kModeSupervisor, next & ~1u, next & 1);
            c.r[15] = 0x08;
        };
        // The coprocessor instructions of the ARM7TDMI, which has no coprocessor. In generated code they are a stop without a condition.
        h.stop = [](A32Context& c, A32Stop why, uint32_t address, uint32_t word) {
            const bool in_thumb = arm_suite::thumb(g_bus.k->before);
            const uint32_t next = address + (in_thumb ? 2 : 4);
            if (why != A32Stop::Undefined) g_bus.wrong += std::string("a stop: ") + a32_stop_name(why);
            c.r[15] = next;
            if (in_thumb || condition(c, word >> 28)) {
                a32_enter_exception(c, kModeUndefined, next, in_thumb);
                c.r[15] = 0x04;
            }
        };
        h.miss = [](A32Context& c, uint8_t*, uint32_t) { a32_leave(c); };
        h.read = [](A32Context&, uint32_t address, uint32_t bytes) { return g_bus.read(address, bytes); };
        h.write = [](A32Context&, uint32_t address, uint32_t value, uint32_t bytes) { g_bus.write(address, bytes, value); };
        return h;
    }();
    return host;
}

class Recorded final : public arm_suite::Memory {
public:
    uint32_t fetch(uint32_t, uint32_t) override { return g_bus.k->word; }
    bool read(uint32_t address, uint32_t bytes, uint32_t& value) override {
        // ldrsh at an odd address: the processor loads the halfword and keeps its upper half, armajitto loads that byte.
        const auto& all = g_bus.k->transfers;
        const bool upper = bytes == 1 && (address & 1) && g_bus.at < all.size() && all[g_bus.at].bytes == 2;
        value = upper ? g_bus.read(address & ~1u, 2) >> 8 : g_bus.read(address, bytes);
        return true;
    }
    bool write(uint32_t address, uint32_t bytes, uint32_t value) override { g_bus.write(address, bytes, value); return true; }
};

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string which = argv[2];
    const bool oracle = which == "oracle", planted = which == "planted";
    Cases cases;
    if (!read(argv[1], cases) || kFunctionCount != cases.all.size()) return planted ? 0 : 1;

    A32Core core(machine());
    Recorded recorded;
    const std::unique_ptr<arm_suite::Oracle> interpreter = arm_suite::interpreter_v4t(recorded);
    std::map<const Aside*, uint32_t> left_out;
    constexpr size_t kCorrections = size_t(arm_suite::Correction::Count);
    uint32_t needed[kCorrections] = {};                                         // cases that the interpreter gets wrong as it is
    std::vector<uint32_t> run(cases.files.size()), wrong(cases.files.size());
    uint32_t reports = 0;
    for (size_t n = 0; n < cases.all.size(); ++n) {
        const Case& k = cases.all[n];
        if (const Aside* const a = aside(k)) {
            ++left_out[a];
            CHECK(!kFunctions[n]);
            continue;
        }
        if (!oracle && !kFunctions[n]) { CHECK(planted); continue; }            // planted: the error is not in this one
        g_bus.begin(k);
        arm_suite::State is = k.before;
        if (oracle) {
            interpreter->as_it_is(true);
            interpreter->step(is);
            g_bus.end();
            const bool right = g_bus.wrong.empty() && difference(is, k.after, counts(k)).empty();
            interpreter->as_it_is(false);
            g_bus.begin(k);
            is = k.before;
            interpreter->step(is);
            needed[size_t(interpreter->corrected())] += !right;
        } else {
            A32Context& c = core.c;
            arm_suite::put(c, is);
            c.depth = 0;
            kFunctions[n](c, nullptr);
            a32_stay(c);
            is = arm_suite::get(c);
            if (c.depth) g_bus.wrong += "a call that still waits";
        }
        g_bus.end();
        std::string text = difference(is, k.after, counts(k));
        if (!g_bus.wrong.empty()) text += (text.empty() ? "" : ", ") + g_bus.wrong;
        ++run[k.file];
        if (text.empty()) continue;
        ++wrong[k.file];
        if (++reports <= 40) std::printf("  %s %u: %08x at %08x, cpsr %08x: %s\n", cases.files[k.file].c_str(), k.number, k.word, k.address, k.before.cpsr, text.c_str());
    }

    uint32_t all_run = 0, all_wrong = 0, all_left = 0;
    for (size_t f = 0; f < cases.files.size(); ++f) {
        if (!planted || run[f]) std::printf("%-32s %3u run, %u wrong\n", cases.files[f].c_str(), run[f], wrong[f]);
        if (!planted) CHECK(run[f] >= 56 || cases.files[f] == "thumb_undefined_bcc");   // of 64
        all_run += run[f];
        all_wrong += wrong[f];
    }
    for (const Aside& a : asides()) {
        const uint32_t count = left_out[&a];
        if (!planted) std::printf("%4u not run, %s: %s (%s)\n", count, a.recording ? "the recording is wrong" : "left open", a.what, a.why);
        CHECK(count);                                                           // each reason has a case that needs it
        all_left += count;
    }
    std::printf("%u cases run, %u wrong, %u not run\n", all_run, all_wrong, all_left);
    CHECK_EQ(all_run + all_left, planted ? all_run + all_left : uint32_t(cases.all.size()));
    for (size_t n = 0; oracle && n < kCorrections; ++n) {
        std::printf("%4u wrong without the correction: %s\n", needed[n], arm_suite::correction_name(arm_suite::Correction(n)));
        CHECK((needed[n] != 0) == (n != 0));                                    // each correction is for something that is there, and nothing else is wrong
    }
    if (planted) {
        const bool shows = all_wrong && !nue_test::failures();
        std::printf(shows ? "the error shows\n" : "nobody noticed the error\n");
        return shows ? 1 : 0;                                                   // the test is one that has to fail
    }
    CHECK_EQ(all_wrong, 0u);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
