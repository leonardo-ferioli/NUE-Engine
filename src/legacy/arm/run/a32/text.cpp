#include "text.hpp"

#include <cstdarg>
#include <cstdio>

namespace nue::legacy::arm {
namespace {

#if defined(__clang__) || defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
std::string say(const char* format, ...) {
    char text[512];
    va_list list;
    va_start(list, format);
    std::vsnprintf(text, sizeof text, format, list);
    va_end(list);
    return text;
}
const A32Code* code_of(const A32Context& c) { return static_cast<const A32Code*>(c.code); }

// The instruction before this place is a call: then the place is where a function returns to. Looks at the guest's code, from the start of a function that a module has.
bool behind_a_call(const A32Context& c, const uint8_t* base, uint32_t key, uint32_t start) {
    const uint32_t at = key & ~1u;
    const auto look = [&](uint32_t address, void* out) {
        if (address < start) return false;
        return base ? a32_read_flat(base, address, out, 4) : a32_read_pages(&c, address, out, 4);
    };
    if (key & 1) {
        uint16_t h[2];
        if (!look(at - 4, h)) return false;
        const bool pair = (h[0] & 0xF800) == 0xF000 && ((h[1] & 0xF800) == 0xF800 || (h[1] & 0xF801) == 0xE800);               // bl, blx
        return pair || (h[1] & 0xFF87) == 0x4780;                                                                              // blx rN
    }
    uint32_t before, two_before;
    if (!look(at - 4, &before)) return false;
    if ((before >> 25) == 0x7D) return true;                                                                                   // blx
    if ((before >> 28) != 15 && ((before & 0x0F000000) == 0x0B000000 || (before & 0x0FFFFFF0) == 0x012FFF30)) return true;     // bl, blx rN
    return look(at - 8, &two_before) && two_before == 0xE1A0E00F;                                                              // mov lr, pc; bx rN
}

// How many of the frames [at - count, at) from the inside out are the same `period` calls again and again.
uint32_t repeats(const A32Context& c, uint32_t at, uint32_t period) {
    uint32_t n = 1;
    while (at >= (n + 1) * period) {
        for (uint32_t i = 1; i <= period; ++i) if (c.frames[at - i].key != c.frames[at - n * period - i].key) return n;
        ++n;
    }
    return n;
}

}  // namespace

std::string a32_where(A32Context& c, uint32_t address) {
    std::string text = c.code ? code_of(c)->describe(address) : say("%08x", address & ~1u);
    char name[160];
    if (c.host->name && c.host->name(c, address & ~1u, name, uint32_t(sizeof name))) {
        name[sizeof name - 1] = 0;
        text.insert(8, " " + std::string(name));
    }
    return text;
}

std::string a32_backtrace(A32Context& c, uint32_t most) {
    std::string text;
    for (int row = 0; row < 2; ++row) {
        text += row ? "  r8 " : "  r0 ";
        for (int n = 0; n < 8; ++n) text += say(" %08x", c.r[row * 8 + n]);
        text += '\n';
    }
    text += say("  n %u z %u c %u v %u, mode %02x, %u calls wait; went last to %s\n", c.n, c.z, c.c, c.v, c.mode, c.depth, a32_where(c, c.r[15]).c_str());
    uint32_t lines = 0;
    for (uint32_t at = c.depth; at > 0;) {
        if (lines++ == most) { text += say("  ... and %u more\n", at); break; }
        uint32_t period = 1, times = 1;                                                 // a recursion, also one of several functions
        for (uint32_t p = 1; p <= 8 && p * 2 <= at; ++p) if (const uint32_t n = repeats(c, at, p); n > 2 && n * p > times * period) { period = p; times = n; }
        for (uint32_t i = 1; i <= period; ++i) {
            const A32Frame& f = c.frames[at - i];
            text += f.key == kA32HostKey ? say("  from the host, sp %08x\n", f.sp) : say("  from %s, sp %08x\n", a32_where(c, f.key).c_str(), f.sp);
        }
        if (times > 1) text += say("  ... the same %u more times\n", times - 1);
        at -= period * times;
    }
    return text;
}

std::string a32_miss_text(A32Context& c, const uint8_t* base, uint32_t key) {
    std::string text = say("arm: the guest goes to %08x (%s), and no translated code begins there (r14 %08x). ", key & ~1u, key & 1 ? "thumb" : "arm", c.r[14]);
    const A32Code* const code = code_of(c);
    if (!code) return text + "The context has no table of functions";
    if (const std::vector<A32Code::Candidate> there = code->candidates(key); !there.empty()) {
        text += say("%zu modules have a function there (", there.size());
        for (size_t i = 0; i < there.size() && i < 8; ++i) text += say("%s%s", i ? ", " : "", there[i].module->name);
        return text + (there.size() > 8 ? ", ...)" : ")") + ", and the bytes in memory are those of none: another overlay is there, which was not recompiled, or the program changed its code";
    }
    const A32Code::Place place = code->at(key);
    if (!place.module) return text + say("Add 0x%x to `entries` of the recompiler's options, or let the interpreter (legacy_arm_interp) run it", key);
    const uint32_t option = key - (place.module->load_base ? *place.module->load_base : 0);
    if (behind_a_call(c, base, key, place.key & ~1u))
        return text + say("That is behind a call in %s whose frame is gone from the host's stack (longjmp, a thread that the game switched, a stack that was dropped). In the options of %s: "
                          "landing_points = [0x%x], or landings = \"all\"", place.module->name, place.module->name, option);
    return text + say("The function before it in %s begins at %08x. In the options of %s: entries = [0x%x] when a function begins there, landing_points = [0x%x] when it is in the middle of one",
                      place.module->name, place.key & ~1u, place.module->name, option, option);
}

}  // namespace nue::legacy::arm
