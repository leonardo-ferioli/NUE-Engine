// What a trace says of small programs, line by line; what it counts; the text written, read and written again; traces that are put together; and lines that are no trace.
#include "asm/assembler.hpp"
#include "guests.hpp"
#include "nue_test.h"
#include "trace_support.hpp"

#include <initializer_list>
#include <set>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::test;

static std::string lines(const std::string& text, const char* beginning) {
    std::string out;
    for (size_t from = 0; from < text.size();) {
        const size_t to = text.find('\n', from);
        const std::string line = text.substr(from, to - from);
        if (line.compare(0, std::strlen(beginning), beginning) == 0) out += line + "\n";
        from = to + 1;
    }
    return out;
}
static bool same_text(const std::string& a, const std::string& b) {
    if (a == b) return true;
    std::printf("---- is\n%s---- and should be\n%s----\n", a.c_str(), b.c_str());
    return false;
}

// By hand from the sources in trace_guests.hpp. A run ends where control never goes on, where the program has written over what is before it, and where it has not come yet.
TEST_CASE(code_in_memory) {
    static const char* const kRuns[] = {
        "ram C000 3E ?? 80 47 FE 40 30 01 14 CD ?? 02 C9\nram FF90 C3 ?? ??\n",
        ("ram C100 21 0C C1 36 14 2E 0E 34 3E C9 00 00\nram C100 C9\nram C10C 14 0E ?? EA 00 C1 04 C9\nram C180 31 8C C1 01 3C 04 C5 00 00 00\nram C18A 3C 04 31 FC DF C9\n"
        "ram C190 08 96 C1 00 00\nram C195 21 FC DF 7D E0 A0 7C E0 A1 C9\nram C1B0 21 B8 E1 36 0C 00 00 00\nram C1B8 0C C9\n"),
        "ram C200 3E C1 E0 46 3E 28 3D 20 FD C9\nram FF80 3E ?? E0 46 3E ?? 3D 20 FD C9\nram FF90 E2 05 20 FD C9\nram FFA0 F3 F5 3E C2 E0 46 3E 28 3D 20 FD F1 00 FB C9\n",
        "ram A000 3E 33 EA 00 A8 04 14 C9\nram CFF9 04 04 04 04 04 04 0C 3E 11 14 1D 20 F3 C9\nram FFF8 FA 00 A8 80 47 37 C9\n",
        "ram C301 1C C9\nram C300 *\n",
        "ram C400 CD 30 42 C9\n",
    };
    static_assert(sizeof kRuns / sizeof kRuns[0] == sizeof kMemoryGuests / sizeof kMemoryGuests[0]);
    for (size_t n = 0; n < sizeof kRuns / sizeof kRuns[0]; ++n) {
        const MemoryGuest& g = kMemoryGuests[n];
        Console m(make_rom(g.source, 4));
        Trace trace;
        trace.watch(m.c);
        run(m.c, uint64_t(g.cycles) * 8);
        const bool good = same_text(lines(trace.write(), "ram"), kRuns[n]);
        if (!good) std::printf("  %s\n", g.name);
        CHECK(good);
        const TraceCounters& c = trace.counters();
        CHECK_EQ(c.rom + c.memory + c.generated, uint64_t(g.instructions));
        CHECK_EQ(c.interpreting, uint64_t(g.cycles) * 8);
    }
}

// The places of the ROM are those that ran, each with the bank that was shown.
TEST_CASE(places_of_the_rom) {
    for (const Guest& g : kGuests) {
        Cartridge m(make_rom(g.source, 4)), other(make_rom(g.source, 4));
        prepare(m, g);
        prepare(other, g);
        Trace trace;
        trace.watch(m.c);
        run(m.c, uint64_t(g.cycles) * 8);

        struct Seen { std::set<std::pair<unsigned, unsigned>> places; unsigned times = 0; } seen;
        Observer observer;
        observer.user = &seen;
        observer.interpreting = [](void* user, const Context& c) {
            if (c.pc >= 0x8000 || c.halt_bug) return;
            Seen& s = *static_cast<Seen*>(user);
            s.places.insert({c.rom_bank[c.pc >> 14], c.pc});
            ++s.times;
        };
        other.c.observer = &observer;
        run(other.c, uint64_t(g.cycles) * 8);

        const std::vector<TracePlace> places = trace.places();
        CHECK_EQ(places.size(), seen.places.size());
        uint64_t times = 0;
        for (const TracePlace& p : places) {
            CHECK(seen.places.count({p.bank, p.address}) == 1);
            times += p.times;
        }
        CHECK_EQ(times, uint64_t(seen.times));
        CHECK_EQ(times, trace.counters().rom);
        CHECK_EQ(trace.counters().rom + trace.counters().memory + trace.counters().never, uint64_t(g.instructions));
    }
}

TEST_CASE(what_is_counted) {
    const auto traced = [](size_t guest, Trace& trace, Cartridge& m) {
        prepare(m, kGuests[guest]);
        trace.watch(m.c);
        run(m.c, uint64_t(kGuests[guest].cycles) * 8);
    };
    // halt: 21 cycles of instructions, 5 to enter the interrupt that comes at 100, asleep from 15 to 100.
    size_t halt = 0, halt_bug = 0, transfer = 0;
    for (size_t n = 0; n < sizeof kGuests / sizeof kGuests[0]; ++n) {
        if (std::string(kGuests[n].name) == "halt") halt = n;
        if (std::string(kGuests[n].name) == "halt_bug") halt_bug = n;
        if (std::string(kGuests[n].name) == "oam_dma_routine") transfer = n;
    }
    Cartridge one(make_rom(kGuests[halt].source, 4)), two(make_rom(kGuests[halt_bug].source, 4)), three(make_rom(kGuests[transfer].source, 4));
    Trace a, b, c;
    traced(halt, a, one);
    CHECK_EQ(a.counters().interpreting, uint64_t(21 * 8));
    CHECK_EQ(a.counters().asleep, uint64_t(85 * 8));
    CHECK_EQ(a.counters().interrupts, uint64_t(5 * 8));
    CHECK(a.report(one.c).find("time: 888 ticks, of which translated 0.0 %, interpreted 18.9 %, asleep 76.6 %, entry of interrupts 4.5 %\n") != std::string::npos);

    // The bytes behind these two HALT are read twice: whatever is translated there is not what runs.
    traced(halt_bug, b, two);
    CHECK_EQ(b.counters().never, uint64_t(2));

    traced(transfer, c, three);
    CHECK_EQ(c.counters().memory, uint64_t(84));
    const std::vector<TracePlace> often = c.most_frequent(3);
    CHECK_EQ(often.size(), size_t(3));
    if (often.size() == 3) {                                       // the loop of 40; then that of the copy, 10
        CHECK(often[0].address == 0xFF86 && often[0].times == 40);
        CHECK(often[1].address == 0xFF87 && often[1].times == 40);
        CHECK(often[2].address == 0x015A && often[2].times == 10);
    }
    CHECK(c.report(three.c).find("84 in memory in 1 runs") != std::string::npos);
    CHECK(c.report(three.c).find("          40  ram FF86\n") != std::string::npos);

    // An opcode that does not exist is no place: the tool would refuse it.
    Cartridge locked(make_rom("@0:0100\nNOP\nDB DD\n", 4));
    Trace d;
    d.watch(locked.c);
    run(locked.c, 800);
    CHECK(d.places().size() == 1 && d.counters().never == 1 && d.counters().asleep > 700);
}

TEST_CASE(written_and_read) {
    const std::string text = "; by hand\n01:4a20  ; a comment\n\n 0:0150\r\n1FF:4000\n20:0150\nram ff80 3e ?? e0 46\n\tram C000 C9\nram C000 3E 05 C9\nram C123 *\nram 8000 CB 7E 18 ??\n00:C000\n";
    Trace trace;
    std::string error = "none";
    CHECK(trace.read(text, &error));
    CHECK_STR(error.c_str(), "none");
    const std::string written = trace.write();
    CHECK(same_text(written.substr(written.find('\n') + 1), "00:0150\n01:4A20\n20:0150\n1FF:4000\nram 8000 CB 7E 18 ??\nram C000 3E 05 C9\nram C000 C9\nram FF80 3E ?? E0 46\nram C123 *\n"));
    CHECK(written[0] == ';');
    Trace again;
    CHECK(again.read(written, &error));
    CHECK(again.write() == written);
    CHECK(again.runs() == trace.runs() && again.generated() == trace.generated());

    // A second file: the same code with another operand, and the same places.
    CHECK(again.read("ram C000 3E 06 C9\n01:4A20\n", &error));
    CHECK(same_text(lines(again.write(), "ram C000"), "ram C000 3E ?? C9\nram C000 C9\n"));
    CHECK_EQ(again.places().size(), size_t(4));
    // One that is read goes on when the machine runs: what is there already is found.
    Cartridge m(make_rom("@0:0100\nLD SP,DFFE\nLD A,3E\nLD (C000),A\nLD A,C9\nLD (C002),A\nCALL C000\nend:\nJR end\n", 4));
    again.watch(m.c);
    run(m.c, 60 * 8);
    CHECK(same_text(lines(again.write(), "ram C000"), "ram C000 3E ?? C9\nram C000 C9\n"));
    CHECK_EQ(again.counters().memory, uint64_t(2));
}

TEST_CASE(what_is_no_trace) {
    struct { const char* text; const char* message; } const kWrong[] = {
        {"01:4A20\nmain\n", "line 2: neither a place of the ROM"},
        {"01:4A20 main\n", "line 1: neither"},
        {"200:4000\n", "line 1: neither"},
        {":4000\n", "line 1: neither"},
        {"1:\n", "line 1: neither"},
        {"ram\n", "line 1: `ram` needs an address"},
        {"ram C000\n", "line 1: `ram` needs"},
        {"ram 4000 C9\n", "line 1: `ram` needs an address from 8000 up"},
        {"ram C000 3E 1G\n", "line 1: `1G` is not a byte"},
        {"ram C000 100\n", "line 1: `100` is not a byte"},
        {"ram C000 3E\n", "line 1: these bytes are not instructions"},                            // half of one
        {"ram C000 DD\n", "line 1: these bytes are not instructions"},                            // no such opcode
        {"ram C000 ?? C9\n", "line 1: these bytes are not instructions"},                         // an opcode does not change
        {"ram C000 CB ??\n", "line 1: these bytes are not instructions"},
        {"\n\nram FFFE 01 02 03\n", "line 3: the run goes over the end"},
    };
    for (const auto& w : kWrong) {
        Trace trace;
        std::string error;
        CHECK(!trace.read(w.text, &error));
        const bool said = error.find(w.message) == 0;
        CHECK(said);
        if (!said) std::printf("  \"%s\" is not \"%s\"\n", error.c_str(), w.message);
    }
    Trace half;
    std::string error;
    CHECK(!half.read("00:0200\nram C000 C9\nwhat\n00:0300\n", &error));
    CHECK(half.places().size() == 1 && half.runs().size() == 1);   // what stands before it
}

// More code than a trace keeps at one address, and the parts around it.
TEST_CASE(versions) {
    // At C000: LD B,05; then an opcode of `opcodes`, LD C,06, RET.
    const auto generated = [](const char* opcodes, unsigned versions) {
        const std::string source = std::string("@0:0100\nLD SP,DFFE\nLD HL,C000\nLD (HL),06\nINC L\nLD (HL),05\nINC L\nINC L\nLD (HL),0E\nINC L\nLD (HL),06\nINC L\nLD (HL),C9\nLD HL,list\nnext:\nLD A,(HL+)\nAND A,A\nend:\nJR Z,end\nLD (C002),A\nCALL C000\nJR next\nlist:\nDB ") + opcodes + ",00\n";
        Cartridge m(make_rom(source, 4));
        TraceOptions options;
        options.versions = versions;
        Trace trace(options);
        trace.watch(m.c);
        run(m.c, 4000);
        return lines(trace.write(), "ram");
    };
    CHECK(same_text(generated("04,0C", 4), "ram C000 06 05 04 0E 06 C9\nram C000 06 05 0C 0E 06 C9\n"));
    CHECK(same_text(generated("04,0C,04,0C", 2), "ram C000 06 05 04 0E 06 C9\nram C000 06 05 0C 0E 06 C9\n"));
    CHECK(same_text(generated("04,0C,14", 2), "ram C000 06 05\nram C003 0E 06 C9\nram C002 *\n"));
    CHECK(same_text(generated("04,0C,14,1C,3C,3D,04", 4), "ram C000 06 05\nram C003 0E 06 C9\nram C002 *\n"));
}

TEST_MAIN_BEGIN
RUN(code_in_memory);
RUN(places_of_the_rom);
RUN(what_is_counted);
RUN(written_and_read);
RUN(what_is_no_trace);
RUN(versions);
TEST_MAIN_END
