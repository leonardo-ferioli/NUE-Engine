// The tables of `switch`, as this compiler writes them, and the computed jump into a run of one-byte instructions. What is recognised, and that a table is read generously
// and trimmed only when something proves where it ends, follows `Analysis::ReadTable`, `SledTable` and `Walk` of XboxXBERecomp (see passes.hpp), adapted, and the notes of
// XboxRecomp2 (doc/docs/function-discovery.md): a case that is missed stops the game, a false one is a label that nothing jumps to.
//
//   cmp eax, 3; ja default; jmp [eax * 4 + table]                      the table has 4 entries
//   movzx ecx, [eax + bytes]; jmp [ecx * 4 + table]                    two levels, also as xor ecx, ecx; mov cl, [eax + bytes]
//   neg ecx; jmp [ecx * 4 + table]                                     the table ends at its base
//   sub ecx, 4; jb below; ... below: jmp [ecx * 4 + table]             the same without a neg
//   and eax, 3; jmp [eax * 4 + table - 4]                              case 0 never happens, and something else stands in its place
//   and ecx, 3; neg ecx; add ecx, end; jmp ecx                         back from `end` over as many instructions of one byte
#include "analyse/guess.hpp"
#include "analyse/trace.hpp"

#include <algorithm>

namespace nue::legacy::x86::tool {
namespace {
using Ranges = std::vector<std::pair<uint32_t, uint32_t>>;
constexpr uint32_t kMostEntries = 4096;                 // of a table without a bound

uint32_t word(std::span<const uint8_t> b) { return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24; }

Ranges merged(Ranges v) {
    std::sort(v.begin(), v.end());
    Ranges out;
    for (const auto& [begin, end] : v) {
        if (!out.empty() && begin <= out.back().second) out.back().second = std::max(out.back().second, end);
        else out.emplace_back(begin, end);
    }
    return out;
}

// Whether something reaches the jump without having passed the instruction that bounds its index.
bool goes_round(const Discovery& found, const std::vector<Insn>& before, const Insn& jump, size_t since) {
    for (size_t k = since + 1; k <= before.size(); ++k) {
        const uint32_t address = k < before.size() ? before[k].address : jump.address;
        if (found.starts.contains(address)) return true;
        const auto a = found.arrivals.find(address);
        if (a != found.arrivals.end() && (a->second.several || a->second.from != before[k - 1].address)) return true;
    }
    return false;
}

struct Reader {
    const Discovery& found;
    const JumpTable* old;                               // what is marked as data because of this very table
    uint32_t base;                                      // the displacement in the jump
    uint32_t bytes = 0;                                 // the table of bytes, when there is one: the addresses end there
    std::vector<uint32_t> targets, slots;
    std::unordered_set<uint32_t> known;

    // An entry. `sure`: the index can have this value; otherwise the first doubt says that the table is over.
    bool take(uint32_t slot, bool sure) {
        const Program& program = found.unit.program;
        const std::span<const uint8_t> b = program.bytes(slot, 4);
        if (b.size() != 4) return false;
        const uint32_t v = word(b);
        if (!program.executable(v) || program.bytes(v, 1).empty() || found.at(v) == Discovery::Data) return false;
        if (!sure && (found.at(v) == Discovery::Inside || is_taken(slot, 4))) return false;
        slots.push_back(slot);
        if (known.insert(v).second) targets.push_back(v);
        return true;
    }
    // These bytes are an instruction, or belong to another table.
    bool is_taken(uint32_t address, uint32_t count) const {
        for (uint32_t n = 0; n < count; ++n) {
            const uint32_t a = address + n;
            if (a != base && a != bytes && found.tables.contains(a)) return true;
            if (bytes && count == 4 && a == bytes) return true;
            if (!found.unit.program.executable(a)) continue;
            const Discovery::Cover c = found.at(a);
            if (c == Discovery::Begin || c == Discovery::Inside) return true;
            if (c == Discovery::Data && !(old && std::any_of(old->bytes.begin(), old->bytes.end(), [&](const auto& r) { return a >= r.first && a < r.second; }))) return true;
        }
        return false;
    }
};

// The addresses that `index` can choose.
void read_addresses(Reader& r, const Trace& index, bool proven) {
    if (index.bounded()) for (uint32_t x = index.low; x <= index.high; ++x) r.take(r.base + 4 * index.value(x), true);
    if (proven) return;
    uint32_t x = index.bounded() ? index.high + 1 : 0;
    for (uint32_t n = 0; n < kMostEntries; ++n, ++x)
        if (!r.take(r.base + 4 * index.value(x), false) && (n || index.bounded())) break;      // the first may be none: case 0 that never happens
    if (r.slots.empty() && index.sign == 1)                                                     // the index counts up to zero, and nothing in sight says so
        for (uint32_t n = 1; n < kMostEntries && r.take(r.base + 4 * (index.offset - n), false); ++n) {}
}

// The addresses that the bytes which `inner` can choose, choose.
Ranges read_two_levels(Reader& r, const Trace& index, const Trace& inner, bool proven) {
    const Program& program = r.found.unit.program;
    Ranges bytes;
    uint32_t entries = 0;                                                                       // one more than the highest byte
    if (inner.bounded()) {
        for (uint32_t x = inner.low; x <= inner.high; ++x) {
            const uint32_t at = index.table + inner.value(x);
            const std::span<const uint8_t> b = program.bytes(at, 1);
            if (b.empty()) continue;
            bytes.emplace_back(at, at + 1);
            entries = std::max(entries, b[0] + 1u);
        }
        for (uint32_t v = 0; v < entries; ++v) r.take(r.base + 4 * index.value(v), true);
    }
    if (proven) return bytes;
    while (entries < 256 && (r.take(r.base + 4 * index.value(entries), false) || (entries == 0 && !inner.bounded()))) ++entries;
    uint32_t x = inner.bounded() ? inner.high + 1 : 0;
    for (uint32_t n = 0; n < kMostEntries; ++n, ++x) {                                          // it runs on while its bytes name an entry
        const uint32_t at = index.table + inner.value(x);
        const std::span<const uint8_t> b = program.bytes(at, 1);
        if (b.empty() || b[0] >= entries || r.is_taken(at, 1)) break;
        bytes.emplace_back(at, at + 1);
    }
    return bytes;
}

std::optional<JumpTable> find_run(const Discovery& found, const Insn& i, const std::vector<Insn>& before, const Trace& t) {
    if (!t.bounded() || t.bits || t.high > 255 || t.high == t.low || goes_round(found, before, i, t.since)) return std::nullopt;
    JumpTable out;
    out.at = i.address;
    const uint32_t last = std::max(t.value(t.low), t.value(t.high));
    for (uint32_t x = t.low; x <= t.high; ++x) {
        const uint32_t a = t.value(x);
        if (!found.unit.program.executable(a) || found.at(a) == Discovery::Data) return std::nullopt;
        const Insn one = found.unit.decoder->at(a);
        if (!one.valid || (a != last && one.d.length != 1)) return std::nullopt;
        out.targets.push_back(a);
    }
    return out;
}
}  // namespace

std::optional<JumpTable> find_jump_table(const Discovery& found, const Insn& i, const std::vector<Insn>& before, bool guess, const JumpTable* old) {
    const Program& program = found.unit.program;
    if (!i.valid || i.operands() != 1) return std::nullopt;
    Trace jump;
    size_t end = before.size();
    if (is_register(i.op[0])) {                                                                 // mov eax, [eax * 4 + table]; jmp eax
        jump = trace(program, before, end, i.address, i.op[0].reg.value);
        if (jump.bits != 32) return find_run(found, i, before, jump);
        if (jump.sign != 1 || jump.offset) return std::nullopt;
        end = jump.loaded;
    } else if (!reads_table(program, i.op[0], jump) || jump.bits != 32) return std::nullopt;

    Reader r{found, old, jump.table, 0, {}, {}, {}};
    JumpTable out;
    out.at = i.address;
    const Trace index = trace(program, before, end, i.address, jump.index);
    Ranges bytes;
    if (index.bits == 8) {
        const Trace inner = trace(program, before, index.loaded, i.address, index.index);
        out.bounded = inner.bounded() && !goes_round(found, before, i, inner.since);
        if (!out.bounded && !guess) return std::nullopt;
        r.bytes = index.table;
        bytes = read_two_levels(r, index, inner, out.bounded);
    } else {
        out.bounded = index.bounded() && !goes_round(found, before, i, index.since);
        if (!out.bounded && !guess) return std::nullopt;
        read_addresses(r, index, out.bounded);
    }
    if (r.targets.empty()) return std::nullopt;
    // `return handlers[n](x)` ends in the same jump: its table lies with the data, and each entry is a function. They are found as pointers, and called.
    if (!program.executable(r.slots.front()) && std::all_of(r.targets.begin(), r.targets.end(), [&](uint32_t t) { return begins_a_function(found, t); })) return std::nullopt;
    for (const uint32_t slot : r.slots) bytes.emplace_back(slot, slot + 4);
    out.bytes = merged(std::move(bytes));
    out.targets = std::move(r.targets);
    return out;
}

// By their bytes, wherever they stand: a table that nothing bounds ends at the latest where the next one begins, and the code of that one may not have been reached.
std::unordered_set<uint32_t> find_table_addresses(const Program& program) {
    std::unordered_set<uint32_t> out;
    for (const Section& s : program.sections) {
        if (!s.execute) continue;
        const std::vector<uint8_t>& b = s.bytes;
        for (size_t n = 0; n + 7 <= b.size(); ++n) {
            size_t at = 0;
            if (b[n] == 0xFF && b[n + 1] == 0x24 && (b[n + 2] & 0xC7) == 0x85 && b[n + 2] != 0xA5) at = n + 3;                      // jmp [r * 4 + table]
            else if (b[n] == 0x0F && b[n + 1] == 0xB6 && (b[n + 2] & 0xC0) == 0x80 && (b[n + 2] & 7) != 4) at = n + 3;              // movzx r, byte [r + table]
            else if (b[n] == 0x8A && (b[n + 1] & 0xC0) == 0x80 && (b[n + 1] & 7) != 4) at = n + 2;                                  // mov r8, [r + table]
            else continue;
            const uint32_t table = word(std::span<const uint8_t>(b).subspan(at, 4));
            if (program.find(table)) out.insert(table);
        }
    }
    return out;
}

void review_jump_tables(Discovery& found) {
    Unit& unit = found.unit;
    std::vector<uint32_t> bounded;
    for (const auto& [at, table] : unit.jump_tables) if (table.bounded && !unit.options.jump_tables.contains(at)) bounded.push_back(at);
    for (const uint32_t at : bounded) {
        const JumpTable old = unit.jump_tables.at(at);
        std::optional<JumpTable> t = find_jump_table(found, unit.decoder->at(at), found.before(at), true, &old);
        if (t && !t->bounded && t->targets.size() > old.targets.size()) found.take(std::move(*t));
    }
}

}  // namespace nue::legacy::x86::tool
