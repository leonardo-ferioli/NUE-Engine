// Traces: the places of the ROM are a set with a count; code in memory is kept as runs.
//
// A run is a promise: whenever one of its instructions was interpreted, all of its bytes were in memory, but for the operands that are marked. A block that the tool makes of it and that compares these bytes is then
// taken at every such moment, so one trace is enough. Keeping it takes three things. An instruction is only counted for a run whose bytes are all there now. A run that has been used grows only over bytes that were the
// same every time so far, which is why the ones behind its end are remembered. And when the code at an address is another one, that is another run, up to a number of versions.
#include "nue_legacy/sm83/trace.hpp"

#include "isa/isa.hpp"
#include "nue_legacy/sm83/program.hpp"

#include <algorithm>
#include <charconv>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>
#include <map>
#include <set>
#include <system_error>
#include <utility>

namespace nue::legacy::sm83 {
namespace {

constexpr size_t kNone = size_t(-1);
constexpr uint64_t kLongAgo = uint64_t(-1);

enum Kind : uint8_t { kOperand = 0, kSecond = 1, kOpcode = 2 };             // of a byte in a run. kSecond: the one after CB, which is an opcode too

struct Run {
    uint16_t address = 0;
    std::vector<uint8_t> bytes, kind, changed;
    std::vector<uint8_t> behind;                                   // what has stood behind the end every time that the run was used
    uint64_t born = kLongAgo;                                      // State::epoch when it was made
    bool goes_on = false;                                          // its last instruction can be followed by the next one
    uint32_t end() const { return uint32_t(address) + uint32_t(bytes.size()); }
};

std::string print(const char* format, ...) {
    char line[512];
    va_list values;
    va_start(values, format);
    std::vsnprintf(line, sizeof line, format, values);
    va_end(values);
    return line;
}

bool can_go_on(const isa::Instruction& i) { return (i.flags & isa::kConditional) || !(i.flags & (isa::kJump | isa::kReturn)); }          // a CALL comes back, HALT wakes up
bool writes(const isa::Instruction& i) { return (i.flags & (isa::kWrites | isa::kCall)) || (i.opcode & 0x1CF) == 0xC5; }                 // the last one: PUSH

void append(Run& r, const isa::Instruction& i, const uint8_t* bytes) {
    for (unsigned k = 0; k < i.length; ++k) {
        r.bytes.push_back(bytes[k]);
        r.kind.push_back(k == 0 ? kOpcode : k == 1 && (i.opcode & 0x100) ? kSecond : kOperand);
        r.changed.push_back(0);
    }
    r.goes_on = can_go_on(i);
}

// The instructions of a run that came as bytes. False: they are not instructions from the first byte to the last one, or an opcode is marked as changing.
bool divide(Run& r) {
    const std::vector<uint8_t> bytes = std::move(r.bytes), changed = std::move(r.changed);
    r.bytes.clear();
    r.changed.clear();
    for (size_t n = 0; n < bytes.size();) {
        uint8_t b[3] = {};
        for (size_t k = 0; k < 3 && n + k < bytes.size(); ++k) b[k] = bytes[n + k];
        const isa::Instruction i = isa::decode(uint16_t(r.address + n), b);
        if (!(i.flags & isa::kExists) || n + i.length > bytes.size()) return false;
        append(r, i, b);
        n += i.length;
    }
    for (size_t k = 0; k < bytes.size(); ++k) if (changed[k] && r.kind[k] != kOperand) return false;
    r.changed = changed;
    return !r.bytes.empty();
}

bool same_code(const Run& a, const Run& b) {
    if (a.address != b.address || a.kind != b.kind) return false;
    for (size_t k = 0; k < a.bytes.size(); ++k) if (a.kind[k] != kOperand && a.bytes[k] != b.bytes[k]) return false;
    return true;
}

// Runs with the same instructions become one: what differs in their operands changes.
std::vector<Run> merged(const std::vector<Run>& runs) {
    std::vector<Run> out;
    std::map<uint16_t, std::vector<size_t>> there;
    for (const Run& r : runs) {
        std::vector<size_t>& here = there[r.address];
        const auto other = std::find_if(here.begin(), here.end(), [&](size_t n) { return same_code(out[n], r); });
        if (other == here.end()) {
            here.push_back(out.size());
            out.push_back(r);
            continue;
        }
        Run& into = out[*other];
        for (size_t k = 0; k < r.bytes.size(); ++k) if (r.changed[k] || r.bytes[k] != into.bytes[k]) into.changed[k] = 1;
        into.behind.clear();
        into.born = kLongAgo;
    }
    return out;
}

bool hexadecimal(std::string_view word, unsigned most, unsigned* out) {
    const auto [end, problem] = std::from_chars(word.data(), word.data() + word.size(), *out, 16);
    return problem == std::errc() && end == word.data() + word.size() && *out <= most;
}

std::vector<std::string_view> split(std::string_view line) {
    std::vector<std::string_view> words;
    for (;;) {
        const size_t from = line.find_first_not_of(" \t\r");
        if (from == std::string_view::npos) return words;
        line.remove_prefix(from);
        const size_t length = std::min(line.size(), line.find_first_of(" \t\r"));
        words.push_back(line.substr(0, length));
        line.remove_prefix(length);
    }
}

}  // namespace

struct Trace::State {
    TraceOptions options;
    TraceCounters counters;
    Observer observer;
    uint64_t since = 0;
    std::map<uint32_t, uint64_t> rom;                              // bank << 16 | address: how often
    std::map<uint16_t, uint64_t> memory;
    std::set<uint16_t> generated;
    std::vector<Run> runs;
    std::map<uint16_t, std::vector<size_t>> begins;                // runs that have an instruction there
    std::map<uint32_t, std::vector<size_t>> ends;                  // runs that end there
    // The last instruction that was interpreted from memory, its run, and when it began. As long as nothing is written memory is the same, and that is one epoch.
    isa::Instruction last;
    size_t current = kNone;
    uint64_t now = 0, epoch = 0;

    void interpreting(const Context& c);
    bool quiet(const Context& c) const;
    size_t find(const Context& c, const isa::Instruction& i, const uint8_t* bytes);
    bool there(const Context& c, Run& r) const;
    void look_behind(const Context& c, Run& r) const;
    void part(uint16_t address);
    void index();
};

// Nothing but the last instruction ran since the last time, and that one wrote nothing.
bool Trace::State::quiet(const Context& c) const {
    if (current == kNone || writes(last)) return false;
    const isa::Row row = isa::row(last.opcode);
    const uint64_t ticks = c.now - now;
    if (c.pc == last.next() && ticks == uint64_t(row.cycles) * c.mcycle) return true;
    return (last.flags & isa::kJump) && !(last.flags & isa::kIndirect) && c.pc == last.target() && ticks == uint64_t(row.cycles_taken) * c.mcycle;
}

// All bytes of the run are in memory now, but for operands: one that is not the same is one that changes.
bool Trace::State::there(const Context& c, Run& r) const {
    const size_t size = r.bytes.size();
    for (size_t k = 0; k < size; ++k) if (r.kind[k] != kOperand && peek(c, uint16_t(r.address + k)) != r.bytes[k]) return false;
    for (size_t k = 0; k < size; ++k) if (r.kind[k] == kOperand && peek(c, uint16_t(r.address + k)) != r.bytes[k]) r.changed[k] = 1;
    size_t n = 0;
    while (n < r.behind.size() && peek(c, uint16_t(r.end() + n)) == r.behind[n]) ++n;
    r.behind.resize(n);
    return true;
}

void Trace::State::look_behind(const Context& c, Run& r) const {
    r.behind.clear();
    for (uint32_t a = r.end(); a < 0x10000 && r.behind.size() < options.behind; ++a) r.behind.push_back(peek(c, uint16_t(a)));
}

void Trace::State::index() {
    begins.clear();
    ends.clear();
    for (size_t n = 0; n < runs.size(); ++n) {
        const Run& r = runs[n];
        for (size_t k = 0; k < r.kind.size(); ++k) if (r.kind[k] == kOpcode) begins[uint16_t(r.address + k)].push_back(n);
        ends[r.end()].push_back(n);
    }
}

// There is generated code at the address: the runs that go through it become what is before and what is behind. Without that every version would be a run from the beginning of the routine to its end.
void Trace::State::part(uint16_t address) {
    generated.insert(address);
    const std::vector<Run> before = std::move(runs);
    runs.clear();
    for (const Run& r : before) {
        const size_t at = size_t(uint16_t(address - r.address));
        if (address < r.address || at >= r.kind.size() || r.kind[at] != kOpcode) { runs.push_back(r); continue; }
        size_t behind = at + 1;
        while (behind < r.kind.size() && r.kind[behind] != kOpcode) ++behind;
        for (const auto& [from, to] : {std::pair<size_t, size_t>(0, at), std::pair<size_t, size_t>(behind, r.kind.size())}) {
            if (from == to) continue;
            Run half;
            half.address = uint16_t(r.address + from);
            half.bytes.assign(r.bytes.begin() + std::ptrdiff_t(from), r.bytes.begin() + std::ptrdiff_t(to));
            half.changed.assign(r.changed.begin() + std::ptrdiff_t(from), r.changed.begin() + std::ptrdiff_t(to));
            if (divide(half)) runs.push_back(std::move(half));     // always: it is a part between two instructions
        }
    }
    runs = merged(runs);
    index();
    current = kNone;
}

// The run that the instruction belongs to; a new one, if it is in none that is there now. kNone: it is generated.
size_t Trace::State::find(const Context& c, const isa::Instruction& i, const uint8_t* bytes) {
    std::vector<size_t>& here = begins[i.address];
    for (size_t n : here) if (there(c, runs[n])) return n;

    std::set<uint16_t> opcodes;
    for (size_t n : here) {
        const Run& r = runs[n];
        const size_t at = size_t(i.address - r.address);
        opcodes.insert(at + 1 < r.kind.size() && r.kind[at + 1] == kSecond ? uint16_t(0x100 | r.bytes[at + 1]) : uint16_t(r.bytes[at]));
    }
    if (!opcodes.count(i.opcode) && opcodes.size() >= options.versions) {
        part(i.address);
        return kNone;
    }

    // One instruction can be in many runs that differ somewhere else. From some number on it is a run by itself: whatever stands around it, that one is there.
    const bool alone = here.size() >= options.versions;
    if (!alone) {
        const auto before = ends.find(i.address);
        if (before != ends.end()) for (size_t n : before->second) {
            Run& r = runs[n];
            if (!r.goes_on || !there(c, r) || r.behind.size() < i.length) continue;
            append(r, i, bytes);
            r.behind.erase(r.behind.begin(), r.behind.begin() + std::ptrdiff_t(i.length));
            if (r.born == epoch) look_behind(c, r);                // nothing has been written since it was made: what is there now was there all the time
            here.push_back(n);
            std::erase(before->second, n);
            ends[r.end()].push_back(n);
            return n;
        }
    }
    Run r;
    r.address = i.address;
    append(r, i, bytes);
    if (!alone) {
        r.born = epoch;
        look_behind(c, r);
    }
    here.push_back(runs.size());
    ends[r.end()].push_back(runs.size());
    runs.push_back(std::move(r));
    return runs.size() - 1;
}

void Trace::State::interpreting(const Context& c) {
    uint8_t bytes[3];
    for (unsigned k = 0; k < 3; ++k) bytes[k] = peek(c, uint16_t(c.pc + k));
    const isa::Instruction i = isa::decode(c.pc, bytes);
    const bool never = c.halt_bug || !(i.flags & isa::kExists) || uint32_t(c.pc) + i.length > 0x10000;
    if (c.pc < 0x8000) {
        current = kNone;
        if (never) { ++counters.never; return; }
        ++counters.rom;
        ++rom[uint32_t(c.rom_bank[c.pc >> 14]) << 16 | c.pc];
        return;
    }
    const bool same = quiet(c);
    if (!same) ++epoch;
    if (never) {
        ++counters.never;
        current = kNone;
        return;
    }
    ++memory[c.pc];
    if (generated.count(c.pc)) current = kNone;
    else {
        const Run* const r = same ? &runs[current] : nullptr;      // the whole run was there a moment ago
        const size_t at = r ? size_t(c.pc) - r->address : 0;       // too large when it is before
        if (!r || at >= r->kind.size() || r->kind[at] != kOpcode) current = find(c, i, bytes);
    }
    ++(current == kNone ? counters.generated : counters.memory);
    last = i;
    now = c.now;
}

Trace::Trace(const TraceOptions& options) : state_(std::make_unique<State>()) {
    state_->options = options;
    state_->observer.user = state_.get();
    state_->observer.interpreting = [](void* user, const Context& c) { static_cast<State*>(user)->interpreting(c); };
    state_->observer.spent = [](void* user, const Context&, Spent what, uint64_t ticks) {
        TraceCounters& n = static_cast<State*>(user)->counters;
        (what == Spent::interpreting ? n.interpreting : what == Spent::asleep ? n.asleep : n.interrupts) += ticks;
    };
}
Trace::~Trace() = default;

void Trace::watch(Context& c) {
    c.observer = &state_->observer;
    state_->since = c.now;
    state_->current = kNone;
}
const TraceCounters& Trace::counters() const { return state_->counters; }

std::vector<TracePlace> Trace::places() const {
    std::vector<TracePlace> out;
    for (const auto& [place, times] : state_->rom) out.push_back({uint16_t(place >> 16), uint16_t(place), times});
    return out;
}

std::vector<TraceRun> Trace::runs() const {
    std::vector<TraceRun> out;
    for (const Run& r : merged(state_->runs)) {
        TraceRun t{r.address, r.bytes, r.changed};
        for (size_t k = 0; k < t.bytes.size(); ++k) if (t.changed[k]) t.bytes[k] = 0;
        out.push_back(std::move(t));
    }
    std::sort(out.begin(), out.end(), [](const TraceRun& a, const TraceRun& b) {
        if (a.address != b.address) return a.address < b.address;
        return a.bytes != b.bytes ? a.bytes < b.bytes : a.changed < b.changed;
    });
    return out;
}

std::vector<uint16_t> Trace::generated() const { return {state_->generated.begin(), state_->generated.end()}; }

std::vector<TracePlace> Trace::most_frequent(size_t count) const {
    std::vector<TracePlace> all = places();
    for (const auto& [address, times] : state_->memory) all.push_back({0, address, times});
    std::erase_if(all, [](const TracePlace& p) { return p.times == 0; });
    std::stable_sort(all.begin(), all.end(), [](const TracePlace& a, const TracePlace& b) { return a.times > b.times; });
    if (all.size() > count) all.resize(count);
    return all;
}

std::string Trace::report(const Context& c, size_t count) const {
    const TraceCounters& n = state_->counters;
    const auto number = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    std::string out = print("interpreted: %llu instructions of the ROM at %zu places, %llu in memory in %zu runs, %llu of generated code, %llu that cannot be translated\n", number(n.rom), state_->rom.size(),
                            number(n.memory), runs().size(), number(n.generated), number(n.never));
    const uint64_t all = c.now - state_->since, known = n.interpreting + n.asleep + n.interrupts;
    const auto share = [&](uint64_t ticks) { return all ? 100.0 * double(ticks) / double(all) : 0.0; };
    out += print("time: %llu ticks, of which translated %.1f %%, interpreted %.1f %%, asleep %.1f %%, entry of interrupts %.1f %%\n", number(all), share(all > known ? all - known : 0), share(n.interpreting), share(n.asleep),
                 share(n.interrupts));
    const std::vector<TracePlace> often = most_frequent(count);
    if (!often.empty()) out += "most frequent:\n";
    for (const TracePlace& p : often) {
        out += print("%12llu  ", number(p.times)) + (p.address < 0x8000 ? print("%02X:%04X", p.bank, p.address) : print("ram %04X%s", p.address, state_->generated.count(p.address) ? ", generated" : "")) + "\n";
    }
    return out;
}

std::string Trace::write() const {
    std::string out = "; What the interpreter of nue_legacy_sm83 had to run, for `traces` of nue_sm83_recomp (nue_legacy/sm83/trace.hpp)\n";
    for (const TracePlace& p : places()) out += print("%02X:%04X\n", p.bank, p.address);
    for (const TraceRun& r : runs()) {
        out += print("ram %04X", r.address);
        for (size_t k = 0; k < r.bytes.size(); ++k) out += r.changed[k] ? std::string(" ??") : print(" %02X", r.bytes[k]);
        out += "\n";
    }
    for (uint16_t address : state_->generated) out += print("ram %04X *\n", address);
    return out;
}

bool Trace::read(std::string_view text, std::string* error) {
    State& s = *state_;
    std::vector<Run> added;
    std::string wrong;
    const auto line = [&](std::string_view content) -> std::string {
        const std::vector<std::string_view> words = split(content.substr(0, content.find(';')));
        if (words.empty()) return {};
        unsigned bank = 0, address = 0;
        if (words[0] != "ram") {
            const size_t colon = words[0].find(':');
            if (words.size() != 1 || colon == std::string_view::npos || !hexadecimal(words[0].substr(0, colon), kBanks - 1, &bank) || !hexadecimal(words[0].substr(colon + 1), 0xFFFF, &address))
                return "neither a place of the ROM (BB:AAAA) nor code in memory (ram AAAA xx xx ...)";
            if (address < 0x8000) s.rom.try_emplace(uint32_t(bank) << 16 | address, 0);
            return {};
        }
        if (words.size() < 3 || !hexadecimal(words[1], 0xFFFF, &address) || address < 0x8000) return "`ram` needs an address from 8000 up, and bytes";
        if (words.size() == 3 && words[2] == "*") {
            s.generated.insert(uint16_t(address));
            return {};
        }
        Run r;
        r.address = uint16_t(address);
        for (size_t w = 2; w < words.size(); ++w) {
            unsigned byte = 0;
            const bool changes = words[w] == "??";
            if (!changes && !hexadecimal(words[w], 0xFF, &byte)) return "`" + std::string(words[w].substr(0, 40)) + "` is not a byte";
            r.bytes.push_back(uint8_t(byte));
            r.changed.push_back(changes);
        }
        if (r.end() > 0x10000) return "the run goes over the end of memory";
        if (!divide(r)) return "these bytes are not instructions one behind the other, with ?? in their operands only";
        added.push_back(std::move(r));
        return {};
    };
    for (size_t number = 1; !text.empty() && wrong.empty(); ++number) {
        const size_t end = text.find('\n');
        wrong = line(text.substr(0, end));
        if (!wrong.empty()) wrong = "line " + std::to_string(number) + ": " + wrong;
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }
    s.runs.insert(s.runs.end(), added.begin(), added.end());
    s.runs = merged(s.runs);
    s.index();
    s.current = kNone;
    if (!wrong.empty() && error) *error = wrong;
    return wrong.empty();
}

}  // namespace nue::legacy::sm83
