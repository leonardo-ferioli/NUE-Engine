#include "nue_legacy/sm83/compare.hpp"

#include "isa/isa.hpp"
#include "nue_legacy/sm83/run.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace nue::legacy::sm83 {
namespace {

struct Field { const char* name; uint64_t (*value)(const Context& c); };
const Field kFields[] = {
    {"now", [](const Context& c) { return c.now; }},               // first: with the time everything else goes apart
    {"a", [](const Context& c) { return uint64_t(c.a); }},
    {"f", [](const Context& c) { return uint64_t(c.f); }},
    {"b", [](const Context& c) { return uint64_t(c.b); }},
    {"c", [](const Context& c) { return uint64_t(c.c); }},
    {"d", [](const Context& c) { return uint64_t(c.d); }},
    {"e", [](const Context& c) { return uint64_t(c.e); }},
    {"h", [](const Context& c) { return uint64_t(c.h); }},
    {"l", [](const Context& c) { return uint64_t(c.l); }},
    {"sp", [](const Context& c) { return uint64_t(c.sp); }},
    {"pc", [](const Context& c) { return uint64_t(c.pc); }},
    {"ime", [](const Context& c) { return uint64_t(c.ime); }},
    {"ei_delay", [](const Context& c) { return uint64_t(c.ei_delay); }},
    {"halted", [](const Context& c) { return uint64_t(c.halted); }},
    {"stopped", [](const Context& c) { return uint64_t(c.stopped); }},
    {"halt_bug", [](const Context& c) { return uint64_t(c.halt_bug); }},
    {"locked", [](const Context& c) { return uint64_t(c.locked); }},
    {"ie", [](const Context& c) { return uint64_t(c.ie); }},
    {"iflag", [](const Context& c) { return uint64_t(c.iflag); }},
    {"mcycle", [](const Context& c) { return uint64_t(c.mcycle); }},
    {"bank at 0000", [](const Context& c) { return uint64_t(c.rom_bank[0]); }},
    {"bank at 4000", [](const Context& c) { return uint64_t(c.rom_bank[1]); }},
    {"bank at D000", [](const Context& c) { return uint64_t(c.wram_bank); }},
};

std::string hex(uint64_t value, int digits) {
    char text[24];
    std::snprintf(text, sizeof text, "%0*llX", digits, static_cast<unsigned long long>(value));
    return text;
}

struct Two {
    std::unique_ptr<ComparedMachine> translated, interpreted;
    uint64_t start = 0;
    Context& a() const { return translated->context(); }
    Context& b() const { return interpreted->context(); }
};

Two two_machines(const CompareOptions& o) {
    Two t;
    t.translated = o.make();
    t.interpreted = o.make();
    t.a().program = o.program;
    t.b().program = nullptr;
    t.start = t.a().now;
    return t;
}

void input(const CompareOptions& o, Two& t, uint64_t frame) {
    if (!o.input) return;
    o.input(*t.translated, frame);
    o.input(*t.interpreted, frame);
}
uint64_t end_of(const CompareOptions& o, const Two& t, uint64_t frame) { return t.start + (frame + 1) * o.ticks; }
void run_both(Two& t, uint64_t until) {
    run(t.a(), until);
    run(t.b(), until);
}
// The state at the beginning of a frame, with its input given. The machines were cut at the same times as when they were compared.
Two replay(const CompareOptions& o, uint64_t frame) {
    Two t = two_machines(o);
    for (uint64_t f = 0; f < frame; ++f) {
        input(o, t, f);
        run_both(t, end_of(o, t, f));
    }
    input(o, t, frame);
    return t;
}

// The first byte from 8000 up that is not the same, or -1.
int memory_differs(const Context& a, const Context& b) {
    for (unsigned page = 8; page < 16; ++page) {
        const uint8_t *one = a.bus.read_page[page], *other = b.bus.read_page[page];
        if (one && other && std::memcmp(one, other, 0x1000) == 0) continue;
        for (unsigned at = page << 12; at < (page + 1) << 12; ++at) if (peek(a, uint16_t(at)) != peek(b, uint16_t(at))) return int(at);
    }
    return -1;
}

bool differ(const Two& t, Difference* d) {
    const Context &a = t.a(), &b = t.b();
    for (const Field& f : kFields) {
        const uint64_t one = f.value(a), other = f.value(b);
        if (one == other) continue;
        d->field = f.name;
        const bool time = &f == kFields;
        const int digits = one > 0xFF || other > 0xFF ? 4 : 2;
        d->translated = time ? std::to_string(one) : hex(one, digits);
        d->interpreted = time ? std::to_string(other) : hex(other, digits);
        return true;
    }
    const int at = memory_differs(a, b);
    if (at >= 0) {
        d->field = "memory " + hex(uint64_t(at), 4);
        d->translated = hex(peek(a, uint16_t(at)), 2);
        d->interpreted = hex(peek(b, uint16_t(at)), 2);
        return true;
    }
    d->field = t.translated->difference(*t.interpreted);
    d->translated.clear();
    d->interpreted.clear();
    return !d->field.empty();
}

// What the machine does next.
void name_place(const Context& c, Difference* d) {
    d->now = c.now;
    d->address = c.pc;
    d->in_memory = c.pc >= 0x8000;
    d->bank = d->in_memory ? uint16_t(0) : c.rom_bank[c.pc >> 14];
    const bool pending = (c.ie & c.iflag & 0x1F) != 0;
    if (c.locked || c.stopped || (c.halted && !pending)) d->text = "asleep";
    else if (c.ime && pending) d->text = "the entry of an interrupt";
    else {
        const uint8_t bytes[3] = {peek(c, c.pc), peek(c, uint16_t(c.pc + 1)), peek(c, uint16_t(c.pc + 2))};
        d->text = isa::decode(c.pc, bytes).text();
    }
}

// Frame `d.frame` ended with a difference. Which instruction was it?
Difference locate(const CompareOptions& o, Difference d) {
    {
        Two t = replay(o, d.frame);
        const uint64_t end = end_of(o, t, d.frame);
        while (t.b().now < end) {
            Difference found = d;
            name_place(t.b(), &found);
            run(t.a(), t.a().now + 1);                             // one instruction, one entry of an interrupt, or one machine cycle asleep; all of a routine, if the port has one of its own there
            run(t.b(), std::max(t.a().now, t.b().now + 1));
            if (!differ(t, &found)) continue;
            found.kind = Difference::Kind::instruction;
            return found;
        }
    }
    // Not like that. From the beginning of the frame in one piece up to some time: up to the end it is there. The first time at which it is there is one instruction behind the wrong one.
    const auto wrong_at = [&](uint64_t time, Difference* found) {
        Two t = replay(o, d.frame);
        run_both(t, time);
        return differ(t, found);
    };
    Two at_start = replay(o, d.frame);
    const uint64_t start = at_start.b().now;
    uint64_t good = start, bad = end_of(o, at_start, d.frame);
    Difference found = d;
    if (!wrong_at(bad, &found)) {
        d.kind = Difference::Kind::unsteady;
        return d;
    }
    while (bad - good > 1) {
        const uint64_t middle = good + (bad - good) / 2;
        Difference here = d;
        if (wrong_at(middle, &here)) {
            bad = middle;
            found = here;
        } else good = middle;
    }
    if (good > start) run_both(at_start, good);
    name_place(at_start.b(), &found);
    found.kind = Difference::Kind::uncut;
    return found;
}

}  // namespace

Difference compare(const CompareOptions& o) {
    Two t = two_machines(o);
    Difference d;
    if (differ(t, &d)) {
        d.kind = Difference::Kind::start;
        name_place(t.b(), &d);
        return d;
    }
    for (uint64_t frame = 0; frame < o.frames; ++frame) {
        input(o, t, frame);
        run_both(t, end_of(o, t, frame));
        d.frame = frame;
        if (differ(t, &d)) return locate(o, std::move(d));
    }
    d.frame = o.frames;
    return d;
}

std::string Difference::message() const {
    if (kind == Kind::none) return std::to_string(frame) + " frames, no difference";
    const std::string what = field + (translated.empty() && interpreted.empty() ? std::string() : " is " + translated + ", and " + interpreted + " when it is interpreted");
    const std::string where = (in_memory ? std::string("ram") : hex(bank, 2)) + (in_memory ? " " : ":") + hex(address, 4) + " " + text;
    switch (kind) {
        case Kind::start: return "two new machines are not the same: " + what;
        case Kind::unsteady: return "frame " + std::to_string(frame) + ": " + what + "; but not when it runs again: something does not depend on guest time and input alone";
        case Kind::uncut: return "frame " + std::to_string(frame) + ", from " + std::to_string(now) + " on, near " + where + ": " + what + "; not when it runs one instruction at a time";
        default: return "frame " + std::to_string(frame) + ", at " + std::to_string(now) + ", " + where + ": " + what;
    }
}

}  // namespace nue::legacy::sm83
