// Functions that no call names: thread entries, handlers, tables of functions. An address of one is in a relocation, in a pair of instructions, or in a word of data, among many addresses that are not. So
// each has to land where a function can begin, and the code there has to hold together from its first instruction to its last.
#include "analyse/analyser.hpp"

#include <algorithm>

namespace nue::legacy::mips::recomp::analyser {

namespace {
constexpr uint32_t kExceptionReturn = 0x42000018;
// jr, j, b: nothing comes after them and their slot by itself
bool ends(uint32_t w) { return (w & 0xFC1FFFFFu) == 0x08 || w >> 26 == 0x02 || w >> 16 == 0x1000; }
bool is_break(uint32_t w) { return (w & 0xFC00003Fu) == 0x0D; }

// Whether the code of `piece` runs into the function of `whole` or jumps into it.
bool goes_back(const Walk& piece, const Walk& whole) {
    constexpr uint8_t kCode = kReached | kSlot;
    for (const Walk::Transfer& t : piece.leaves) if (whole.mark(t.target) & kCode) return true;
    for (uint32_t at = piece.begin; at < piece.end; at += 4) if ((piece.mark(at) & kCode) && (whole.mark(at) & kCode)) return true;
    return false;
}
}  // namespace

bool Analyser::in_table(uint32_t section, uint32_t address) const {
    auto it = tables_.upper_bound({section, address});
    if (it == tables_.begin()) return false;
    --it;
    return it->first.first == section && address < it->second;
}

// Whether what lies before `address`, padding left out, is an end: of a function, of a table, or a jump with its slot.
bool Analyser::after_end(unsigned c, uint32_t address) {
    const Code& code = image_.code[c];
    const auto here = containing(c, address);
    uint32_t p = address;
    for (;;) {
        if (p == code.begin) return true;
        const auto before = containing(c, p - 4);
        if ((before != found_[c].end() && before != here) || image_.excluded(p - 4) || in_table(code.section, p - 4)) return true;
        if (code.word(p - 4) != 0) break;
        p -= 4;
    }
    const uint32_t last = p - 4;                                           // the last word that is not 0
    if (p != address && ends(code.word(last))) return true;                // its slot was a nop
    if (last != code.begin && ends(code.word(last - 4))) return true;
    return code.word(last) == kExceptionReturn || is_break(code.word(last));
}

bool Analyser::begins(unsigned c, uint32_t address) { return after_end(c, address) || prologue(image_.code[c], address); }

// Whether a function that is only a guess calls or jumps to something that can be one.
bool Analyser::sound(unsigned c, const Walk& w, const Walk::Transfer& t, bool call) {
    if (t.section >= 0 || image_.imported(t.target) || t.target - w.begin < w.end - w.begin) return true;
    const std::vector<unsigned> to = homes(c, t.target);
    if (to.empty()) return call;                                           // another image, which this one is linked with
    if (to.size() > 1) return true;
    const auto there = containing(to[0], t.target);
    if (there != found_[to[0]].end()) {
        if (there->first == t.target || !there->second.certain) return true;
        // In the middle of a function: a second entry, where the function runs on from the first one, and to which it may jump as well. Never a delay slot.
        const uint8_t mark = there->second.walk.mark(t.target);
        if (mark) return (mark & kReached) && !(mark & kSlot);
    }
    const Instruction& i = image_.code[to[0]].at(t.target);
    return i.valid && !i.nop() && look(to[0], extent(to[0], t.target, 0)).problems.empty();
}

bool Analyser::passes(unsigned c, const Walk& w, Source source) {
    if (!w.problems.empty() || w.end == w.begin) return false;
    if (source == Source::jump) return true;                               // no more and no less than whoever jumps there
    if (w.unbalanced) return false;
    const bool kept = std::all_of(w.calls.begin(), w.calls.end(), [](const Walk::Transfer& t) { return t.kept_ra; });        // who calls has to keep its own way back
    const bool whole = (w.comes_home || w.goes_away || w.stops) && !w.falls;
    if (source == Source::exact) return begins(c, w.begin) || (whole && kept && !w.odd_reads);
    // Data that something reads is not code, whatever it decodes to.
    for (auto t = touched_[c].lower_bound(w.begin); t != touched_[c].end() && *t < w.end; ++t) if (w.mark(*t) & (kReached | kSlot)) return false;
    if (source == Source::pair) return true;
    if (!whole || !kept) return false;
    if (source == Source::gap) {
        // Small numbers in data are system calls and jumps as well. Code that nobody mentions has to return, or go to another function, or call one that does not come back.
        if (w.odd_reads || !(w.comes_home || (w.goes_away && w.pointer_jumps.empty()) || !w.calls.empty())) return false;
    }
    return std::all_of(w.calls.begin(), w.calls.end(), [&](const Walk::Transfer& t) { return sound(c, w, t, true); })
        && std::all_of(w.leaves.begin(), w.leaves.end(), [&](const Walk::Transfer& t) { return sound(c, w, t, source != Source::gap); });
}

// `address` is in a function, which nothing in it leads to: somebody said how long the function is, or the code there goes on in the function. Whoever has the address can come there: through a jump that was
// not understood, or from outside.
bool Analyser::land(unsigned c, Functions::iterator in, uint32_t address, Source source) {
    const Code& code = image_.code[c];
    Found& f = in->second;
    if (source == Source::gap || (source == Source::word && f.walk.pointer_jumps.empty())) return false;
    if (!code.at(address).valid || code.word(address) == 0 || touched_[c].count(address)) return false;
    Extent rest;
    rest.begin = address;
    rest.limit = f.end;
    rest.sized = true;
    if (!look(c, rest).problems.empty() || !f.landings.insert(address).second) return false;
    queue_.insert({c, in->first});
    close();
    return true;
}

bool Analyser::consider(unsigned c, uint32_t address, Source source, uint32_t size) {
    const Code& code = image_.code[c];
    if (!code.has(address) || image_.imported(address) || image_.excluded(address) || in_table(code.section, address)) return false;
    const auto in = containing(c, address);
    const bool inside = in != found_[c].end();
    if (inside) {
        if (in->first == address || !in->second.certain) return false;      // inside a guess nothing is decided
        const uint8_t mark = in->second.walk.mark(address);
        if (mark & (kReached | kSlot)) {
            // Code of the function, and a label if anything (finish). But where only the way back from a call leads to it, the call was one that does not come back.
            if (!(mark & kAfterCall) || (mark & kJoined) || source == Source::gap || in->second.size) return false;
            start(c, address, size);
            close();
            return true;
        }
        if (in->second.size) return land(c, in, address, source);
    }
    if (!code.at(address).valid) return false;
    if (source != Source::exact && (code.word(address) == 0 || touched_[c].count(address) || !begins(c, address))) return false;
    const Walk w = look(c, extent(c, address, size));
    if (!passes(c, w, source)) return false;
    const size_t before = changes_;
    if (inside) {                                                          // between two parts of a function: another one, or a piece of it that nothing leads to
        if (goes_back(w, in->second.walk)) return land(c, in, address, source);
        start(c, address, size);
    } else {
        Found& f = found_[c][address];
        f.source = source;
        f.size = size;
        queue_.insert({c, address});
    }
    close();
    // What it calls may have shown that it is no function after all; that is something new only when something else came out of it.
    return changes_ != before || found_[c].count(address) != 0;
}

bool Analyser::exact() {
    bool any = false;
    for (const Place& p : exact_) any = consider(p.code, p.address, Source::exact, p.size) || any;
    return any;
}

bool Analyser::pairs() {
    std::set<std::pair<unsigned, uint32_t>> formed = perhaps_;
    for (unsigned c = 0; c < found_.size(); ++c) for (const auto& [address, f] : found_[c]) for (uint32_t a : f.walk.formed) for (unsigned h : homes(c, a)) formed.insert({h, a});
    bool any = false;
    for (const auto& [c, address] : formed) any = consider(c, address, Source::pair) || any;
    return any;
}

bool Analyser::words() {
    bool any = false;
    for (const Word& w : words_) {
        if (in_table(w.section, w.address)) continue;
        const int c = image_.code_of(w.section);
        if (c >= 0) {                                                      // an instruction, and not data
            const auto in = containing(unsigned(c), w.address);
            if (in != found_[unsigned(c)].end() && (in->second.walk.mark(w.address) & (kReached | kSlot))) continue;
        }
        for (unsigned h : c >= 0 ? homes(unsigned(c), w.value) : image_.holders(w.value)) any = consider(h, w.value, Source::word) || any;
    }
    return any;
}

}  // namespace nue::legacy::mips::recomp::analyser
