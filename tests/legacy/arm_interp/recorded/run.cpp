// The interpreter on the recorded instructions of an ARM7TDMI (tests/legacy/arm/a32/third_party/singlesteptests): each is run alone from its state, and every register, bank and status
// register and all that goes over the bus is compared. The memory is the recording: the pages are empty, so the fetch and each access reach the console's host->read and host->write.
//
//   run <cases.bin>
//
// The recompiler leaves 105 of the 2,880 out. The interpreter runs those as well where the recording is right: it only gets to a word when the guest does, and then what the processor
// does with it is the answer, also where ARM's manual gives none.
#include "a32/single_step/cases.hpp"

#include "nue_legacy/arm_interp/interp.hpp"
#include "nue_test.h"

#include <cstring>

using namespace nue::legacy::arm;
using namespace single_step;

namespace {

struct Bus {
    const Case* k = nullptr;
    size_t at = 0;
    uint32_t fetches = 0;                                       // that are still to come: one, or a second one when the word is the first half of a Thumb bl
    std::string wrong;

    void begin(const Case& c) { k = &c; at = 0; fetches = arm_suite::thumb(c.before) && c.word >> 11 == 30 ? 2 : 1; wrong.clear(); }
    void say(const char* format, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        char text[128];
        std::snprintf(text, sizeof text, format, a, b, c, d);
        wrong += (wrong.empty() ? "" : ", ") + std::string(text);
    }
    uint32_t read(uint32_t address, uint32_t bytes) {
        if (fetches) {
            --fetches;
            if (address == k->address && bytes == (arm_suite::thumb(k->before) ? 2u : 4u)) return k->word;
            if (address != k->address + 2 || bytes != 2) say("fetches %u bytes at %08x", bytes, address, 0, 0);
            return 0x46C0;                                      // mov r8, r8: the half that was recorded stands alone
        }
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
Bus g_bus;

// C after a multiplication is a value that ARM calls meaningless. The bits of the status register below the flags cannot be set on the processor, and the recording has them; of a saved
// status register it has the highest bit of the mode wrong. ares leaves the same three out.
arm_suite::Counts counts(const Case& k) {
    const uint32_t w = k.word;
    const bool multiplies = arm_suite::thumb(k.before) ? (w & 0xFFC0) == 0x4340 : (w & 0x0F0000F0) == 0x00000090;
    const uint32_t cpsr = multiplies ? 0xD00000FF : 0xF00000FF;
    return {cpsr, cpsr & ~0x10u};
}

// What is not run: where the recording is wrong; an msr that changes the state, which only bx does here; and halfword transfers that move pc as their base, of which pc has 4 too much
// in the recording, as in the word transfers that ares found.
bool left_out(const Case& k) {
    const Aside* const a = aside(k);
    if (!a) return false;
    if (a->recording || !std::strcmp(a->what, "msr that sets the bit for Thumb")) return true;
    const uint32_t w = k.word;
    return !arm_suite::thumb(k.before) && (w & 0x0E000090) == 0x00000090 && (w & 0x60) && (w >> 16 & 15) == 15 && (!(w >> 24 & 1) || (w >> 21 & 1));
}

const A32Host& machine() {
    static const A32Host host = [] {
        A32Host h = a32_default_host();
        h.svc = [](A32Context& c, uint8_t*, uint32_t) {
            const uint32_t next = c.r[15];
            a32_enter_exception(c, kModeSupervisor, next & ~1u, next & 1);
            c.r[15] = 0x08;
        };
        // An undefined instruction; the interpreter gets there only when its condition holds.
        h.stop = [](A32Context& c, A32Stop why, uint32_t address, uint32_t word) {
            const bool in_thumb = arm_suite::thumb(g_bus.k->before);
            if (why != A32Stop::Undefined || address != g_bus.k->address || word != g_bus.k->word) g_bus.wrong += std::string("a stop: ") + a32_stop_name(why);
            a32_enter_exception(c, kModeUndefined, address + (in_thumb ? 2 : 4), in_thumb);
            c.r[15] = 0x04;
        };
        h.poll = [](A32Context& c, uint8_t*) { a32_leave(c); };                                             // one instruction and no more
        h.read = [](A32Context&, uint32_t address, uint32_t bytes) { return g_bus.read(address, bytes); };
        h.write = [](A32Context&, uint32_t address, uint32_t value, uint32_t bytes) { g_bus.write(address, bytes, value); };
        return h;
    }();
    return host;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Cases cases;
    if (!read(argv[1], cases)) return 1;
    A32Core core(machine());
    A32Context& c = core.c;
    uint32_t run = 0, wrong = 0, others = 0;                    // others: that the recompiler refuses
    std::vector<uint32_t> of_file(cases.files.size());
    for (const Case& k : cases.all) {
        if (left_out(k)) continue;
        ++run;
        ++of_file[k.file];
        others += aside(k) != nullptr;
        g_bus.begin(k);
        arm_suite::put(c, k.before);
        c.depth = 0;
        c.budget = 2;                                           // the second instruction asks the console, and that is the end
        const A32InterpResult r = a32_interpret(c, nullptr, c.r[15], Isa::V4T);
        a32_stay(c);
        g_bus.end();
        const arm_suite::State is = arm_suite::get(c);
        std::string text = difference(is, k.after, counts(k));
        if (!g_bus.wrong.empty()) text += (text.empty() ? "" : ", ") + g_bus.wrong;
        if (r.instructions != 1) text += ", " + std::to_string(r.instructions) + " instructions";
        if (c.depth || g_bus.fetches) text += ", something is left";
        if (text.empty()) continue;
        if (++wrong <= 60) std::printf("  %s %u: %08x at %08x, cpsr %08x: %s\n", cases.files[k.file].c_str(), k.number, k.word, k.address, k.before.cpsr, text.c_str());
    }
    std::printf("%u cases run, %u wrong, %zu not run; %u of them the recompiler refuses\n", run, wrong, cases.all.size() - run, others);
    for (size_t f = 0; f < cases.files.size(); ++f) CHECK(of_file[f] >= 60 || cases.files[f] == "thumb_undefined_bcc");       // of 64
    CHECK_EQ(run, 2802u);
    CHECK_EQ(others, 27u);
    CHECK_EQ(wrong, 0u);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
