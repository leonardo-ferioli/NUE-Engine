// The offsets inside FuncInfo and what hangs from it follow `Analysis::EhContinuations` of XboxXBERecomp (tools/recomp/analysis.cpp, commit
// 5698638aed5cdd76975d1d3071adb2d395d1a8e5, MIT: licenses/XboxXBERecomp-MIT.txt), adapted. A number that happens to look like a table must not make functions, so
// everything in one is checked against what it can be.
#include "analyse/exceptions.hpp"
#include "analyse/passes.hpp"

namespace nue::legacy::x86::tool {
namespace {
constexpr uint32_t kMostStates = 0x4000, kMostBlocks = 256, kFirstMagic = 0x19930520, kLastMagic = 0x19930522;

struct Words {                                                                  // in a row
    const Program& program;
    uint32_t at;
    bool good = true;                                                           // all of them were in the file
    uint32_t next() {
        const std::span<const uint8_t> b = program.bytes(at, 4);
        at += 4;
        if (b.size() == 4) return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
        good = false;
        return 0;
    }
};

// Of a table that is otherwise whole: an address in the middle of what was read as an instruction is left out, one outside of the code sections refuses the table.
bool take(const Unit& unit, uint32_t address, std::vector<uint32_t>& functions) {
    if (!address) return true;
    if (!unit.program.executable(address)) return false;
    if (is_code(unit, address)) functions.push_back(address);
    return true;
}
}  // namespace

bool is_code(const Unit& unit, uint32_t address) {
    const Section* const s = unit.program.find(address);
    if (!s || !s->execute || address - s->address >= s->bytes.size()) return false;
    const auto cover = unit.cover.find(s);
    if (cover == unit.cover.end()) return true;
    const uint8_t what = cover->second[address - s->address];
    return what == Discovery::Unknown || what == Discovery::Begin;
}

bool read_scope_table(const Unit& unit, uint32_t address, const std::set<uint32_t>& tables, ScopeTable& table) {
    table.address = address;
    table.levels.clear();
    if (address % 4) return false;
    Words w{unit.program, address};
    while (table.levels.size() < kMostStates && (w.at == address || !tables.contains(w.at))) {
        ScopeTable::Level l{};
        l.outer = w.next();
        l.filter = w.next();
        l.handler = w.next();
        if (!w.good || (l.outer != ScopeTable::kNone && l.outer >= table.levels.size())) break;
        if ((l.filter && !is_code(unit, l.filter)) || !is_code(unit, l.handler)) break;
        table.levels.push_back(l);
    }
    return !table.levels.empty();
}

bool is_frame_table(const Program& program, uint32_t address) {
    if (address % 4) return false;
    Words w{program, address};
    const uint32_t magic = w.next();
    return magic >= kFirstMagic && magic <= kLastMagic;
}

bool read_frame_table(const Unit& unit, uint32_t address, FrameTable& table) {
    table = {};
    if (!is_frame_table(unit.program, address)) return false;
    Words w{unit.program, address};
    const uint32_t magic = w.next(), states = w.next(), unwind = w.next(), tries = w.next(), map = w.next();
    if (!w.good || states > kMostStates || tries > states) return false;
    table.bytes.emplace_back(address, address + 28 + 4 * (magic - kFirstMagic));             // each later kind has a word more
    if (states) table.bytes.emplace_back(unwind, unwind + 8 * states);
    if (tries) table.bytes.emplace_back(map, map + 20 * tries);

    Words u{unit.program, unwind};
    for (uint32_t n = 0; n < states; ++n) {
        const uint32_t next = u.next(), action = u.next();
        if (!u.good || (next != 0xFFFFFFFF && next >= states) || !take(unit, action, table.actions)) return false;
    }
    Words m{unit.program, map};
    for (uint32_t n = 0; n < tries; ++n) {
        FrameTable::Try t{};
        t.low = m.next();
        t.high = m.next();
        t.catch_high = m.next();
        const uint32_t count = m.next(), handlers = m.next();
        if (!m.good || t.low > t.high || t.high > t.catch_high || t.catch_high >= states || count == 0 || count > kMostBlocks) return false;
        Words h{unit.program, handlers};
        for (uint32_t k = 0; k < count; ++k) {
            h.next();                                                           // const, by reference; the type; where in the frame the object goes
            const uint32_t type = h.next();
            h.next();
            const uint32_t block = h.next();
            if (!h.good || (type && !unit.program.find(type)) || !block || !take(unit, block, t.blocks)) return false;
        }
        table.bytes.emplace_back(handlers, handlers + 16 * count);
        table.tries.push_back(std::move(t));
    }
    return true;
}

bool read_throw_table(const Unit& unit, uint32_t address, ThrowTable& table) {
    table = {};
    if (address % 4 || !unit.program.find(address)) return false;
    Words w{unit.program, address};
    const uint32_t flags = w.next(), destructor = w.next(), older = w.next(), types = w.next();
    if (!w.good || flags > 31 || types % 4 || !take(unit, destructor, table.functions) || !take(unit, older, table.functions)) return false;
    Words list{unit.program, types};
    const uint32_t count = list.next();
    if (!list.good || count == 0 || count > kMostBlocks) return false;
    table.bytes.emplace_back(address, address + 16);
    table.bytes.emplace_back(types, types + 4 + 4 * count);
    for (uint32_t n = 0; n < count; ++n) {
        const uint32_t type = list.next();
        Words t{unit.program, type};
        const uint32_t properties = t.next(), description = t.next();
        t.next(); t.next(); t.next(); t.next();                                 // where a base class lies in the object, and its size
        const uint32_t copy = t.next();
        if (!list.good || !t.good || type % 4 || properties > 31 || !take(unit, copy, table.functions)) return false;
        const std::span<const uint8_t> name = unit.program.bytes(description + 8, 1);         // of type_info, as the compiler decorates it: ".H", ".?AVthing@@"
        if (name.empty() || name[0] != '.') return false;
        table.bytes.emplace_back(type, type + 28);
    }
    return true;
}

}  // namespace nue::legacy::x86::tool
