// Places to resume at: __except blocks, where a catch block says that its function goes on, what stands behind a call of setjmp. Each becomes a function of its own, and
// the function whose activation goes on there catches who throws to it (resume.hpp). What the run time calls and what comes back from it is an ordinary function: filters,
// __finally blocks, catch blocks, what undoes a state.
//
// A catch or __finally block can have a try inside it. It runs in the frame of the function around it, but its host frame is another one, and it is the block that goes on.
// So the block owns those places as well; which of the two is meant is decided when somebody throws, from the inside out.
#include "analyse/exceptions.hpp"
#include "analyse/passes.hpp"

#include <fmt/format.h>

#include <algorithm>

namespace nue::legacy::x86::tool {
namespace {
constexpr size_t kMostOfABlock = 4096;                  // instructions

struct Frame {
    std::vector<uint32_t> sites;                        // the instructions that install it: who has one of them has the places. None: only the table is known
    std::vector<uint32_t> functions, places;
    std::vector<std::pair<uint32_t, uint32_t>> inner;   // a block, and a place of a try inside it
    ByteRanges bytes;                                   // the tables
};

// Every instruction that control reaches from here, except through calls.
std::vector<uint32_t> reach(const Unit& unit, uint32_t start) {
    std::vector<uint32_t> code, places{start};
    std::unordered_set<uint32_t> seen;
    while (!places.empty() && code.size() < kMostOfABlock) {
        uint32_t address = places.back();
        places.pop_back();
        while (seen.insert(address).second && !unit.is_data(address)) {
            const Insn i = unit.decoder->at(address);
            if (!i.valid) break;
            code.push_back(address);
            const Flow f = unit.flow(i);
            if (f.kind == Flow::Jump || f.kind == Flow::Branch) places.push_back(f.target);
            if (f.kind == Flow::IndirectJump)
                if (const auto table = unit.jump_tables.find(address); table != unit.jump_tables.end()) places.insert(places.end(), table->second.targets.begin(), table->second.targets.end());
            if (f.kind == Flow::Jump || f.kind == Flow::IndirectJump || f.kind == Flow::Return || f.kind == Flow::Stop || !f.next) break;
            address = f.next;
        }
    }
    return code;
}

// What eax holds here is returned, on one path at least.
bool is_returned(const Unit& unit, uint32_t address) {
    std::vector<uint32_t> places{address};
    for (int n = 0; n < 32 && !places.empty(); ++n) {
        const Insn i = unit.decoder->at(places.back());
        places.pop_back();
        const Flow f = unit.flow(i);
        if (f.kind == Flow::Return) return true;
        if (f.kind == Flow::Jump || f.kind == Flow::Branch) places.push_back(f.target);
        if (f.kind == Flow::Branch || (f.kind == Flow::Next && !writes(i, ZYDIS_REGISTER_EAX))) places.push_back(f.next);
    }
    return false;
}

// A catch block returns the place where its function goes on: mov eax, place; ret. Between the two may stand what restores registers, and ways out that share their ret.
void find_continuations(const Unit& unit, uint32_t block, std::set<uint32_t>& places) {
    for (const uint32_t address : reach(unit, block)) {
        const Insn i = unit.decoder->at(address);
        if (i.mnemonic() != ZYDIS_MNEMONIC_MOV || !is_register(i.op[0]) || i.op[0].reg.value != ZYDIS_REGISTER_EAX || !is_immediate(i.op[1])) continue;
        const uint32_t place = uint32_t(i.op[1].imm.value.u);
        if (is_code(unit, place) && is_returned(unit, i.end())) places.insert(place);
    }
}

// The levels that a __finally block may enter: mov dword ptr [ebp - 4], level; and dword ptr [ebp - 4], 0. When it writes a register there, any of them: a level that is
// not inside the block never goes on while the block runs, so one too many does no harm.
std::set<uint32_t> levels_entered(const Unit& unit, uint32_t block, uint32_t count) {
    std::set<uint32_t> levels;
    for (const uint32_t address : reach(unit, block)) {
        const Insn i = unit.decoder->at(address);
        const ZydisDecodedOperand &to = i.op[0], &from = i.op[1];
        if (i.operands() != 2 || !is_memory(to) || to.mem.base != ZYDIS_REGISTER_EBP || to.mem.index != ZYDIS_REGISTER_NONE || to.mem.disp.value != -4) continue;
        const bool moves = i.mnemonic() == ZYDIS_MNEMONIC_MOV;
        if (moves && is_register(from)) for (uint32_t n = 0; n < count; ++n) levels.insert(n);
        if (!is_immediate(from)) continue;
        const uint32_t v = uint32_t(from.imm.value.u);
        if (moves || (i.mnemonic() == ZYDIS_MNEMONIC_AND && v == 0)) levels.insert(v);
    }
    return levels;
}

Frame frame_of(const Unit& unit, const ScopeTable& table) {
    Frame f;
    f.bytes.emplace_back(table.address, table.address + 12 * uint32_t(table.levels.size()));
    const auto encloses = [&](uint32_t level, uint32_t inner) {
        for (; inner != ScopeTable::kNone; inner = table.levels[inner].outer) if (inner == level) return true;
        return false;
    };
    for (uint32_t n = 0; n < table.levels.size(); ++n) {
        const ScopeTable::Level& l = table.levels[n];
        if (l.filter) {
            f.functions.push_back(l.filter);
            f.places.push_back(l.handler);
            continue;
        }
        f.functions.push_back(l.handler);
        for (const uint32_t level : levels_entered(unit, l.handler, uint32_t(table.levels.size())))
            if (level < table.levels.size() && table.levels[level].filter && !encloses(level, n)) f.inner.emplace_back(l.handler, table.levels[level].handler);
    }
    return f;
}

Frame frame_of(const Unit& unit, const FrameTable& table) {
    Frame f;
    f.bytes = table.bytes;
    f.functions = table.actions;
    const size_t count = table.tries.size();
    // The code that ends in a return with the place where the function around the try goes on: its catch blocks, and what goes on inside them after a try of their own.
    std::vector<std::set<uint32_t>> blocks(count), places(count);
    for (size_t n = 0; n < count; ++n) {
        blocks[n].insert(table.tries[n].blocks.begin(), table.tries[n].blocks.end());
        f.functions.insert(f.functions.end(), table.tries[n].blocks.begin(), table.tries[n].blocks.end());
    }
    const auto around = [&](size_t n) {                 // the innermost try whose catch blocks have this one inside; the states say so. `count`: none
        const FrameTable::Try& t = table.tries[n];
        size_t best = count;
        for (size_t k = 0; k < count; ++k) {
            const FrameTable::Try& o = table.tries[k];
            if (k == n || o.high >= t.low || t.high > o.catch_high) continue;
            if (best == count || o.catch_high - o.high < table.tries[best].catch_high - table.tries[best].high) best = k;
        }
        return best;
    };
    for (bool more = true; more;) {
        more = false;
        for (size_t n = 0; n < count; ++n) {
            const size_t before = places[n].size();
            for (const uint32_t b : blocks[n]) find_continuations(unit, b, places[n]);
            more = more || places[n].size() != before;
            if (const size_t o = around(n); o != count) for (const uint32_t p : places[n]) more = blocks[o].insert(p).second || more;
        }
    }
    for (size_t n = 0; n < count; ++n) {
        const size_t o = around(n);
        for (const uint32_t p : places[n]) {
            f.places.push_back(p);
            if (o != count) for (const uint32_t block : table.tries[o].blocks) f.inner.emplace_back(block, p);
        }
    }
    return f;
}

std::vector<Frame> read_frames(const Unit& unit, const ExceptionCode& code) {
    std::vector<Frame> out;
    std::map<uint32_t, std::vector<uint32_t>> scopes, states;       // the tables, and who installs a frame with them
    std::set<uint32_t> tables;
    for (const auto& [site, table] : code.scopes) {
        scopes[table].push_back(site);
        tables.insert(table);
    }
    for (const uint32_t table : code.frame_tables) states[table];
    for (const auto& [site, table] : code.frames) states[table].push_back(site);
    ScopeTable levels;
    for (const auto& [table, sites] : scopes) {
        if (!read_scope_table(unit, table, tables, levels)) continue;
        out.push_back(frame_of(unit, levels));
        out.back().sites = sites;
    }
    FrameTable tries;
    for (const auto& [table, sites] : states) {
        if (!read_frame_table(unit, table, tries)) continue;
        out.push_back(frame_of(unit, tries));
        out.back().sites = sites;
    }
    return out;
}

// Linkers put constant data among the code when they are told to join the two.
void set_aside(Discovery& found, const ByteRanges& ranges) {
    for (const auto& [begin, end] : ranges) {
        if (!found.unit.program.executable(begin)) continue;
        for (uint32_t a = begin; a < end; ++a) if (found.at(a) == Discovery::Unknown) found.mark(a, 1, Discovery::Data, Discovery::Data);
    }
}

void own(Unit& unit, Function& f, uint32_t place) {
    if (!unit.functions.contains(place)) return;
    f.resume.insert(place);
    const auto [known, fresh] = unit.resume.emplace(place, f.entry);
    // The owner by name is the best known of them, and a copy of its code only when there is no other.
    const auto rank = [](const Function& g) { return g.start == Start::Resume ? 100 : int(g.start); };
    if (!fresh && rank(f) < rank(unit.functions.at(known->second))) known->second = f.entry;
}

// For a place that no table and no call explains: the functions whose body leads there; or those that share code with it, as the function around an __except block does
// from the end of the block on; or the one that stands before it.
void find_owner(Unit& unit, uint32_t place) {
    const auto at = unit.functions.find(place);
    if (at == unit.functions.end()) return unit.problem(fmt::format("{:08X}: a place to resume at, and there is no code", place));
    const std::vector<uint32_t>& code = at->second.code;
    std::vector<Function*> leads, shares;
    Function* before = nullptr;
    for (auto& [address, f] : unit.functions) {
        if (f.start == Start::Resume || address == place || f.code.empty()) continue;
        if (address < place) before = &f;
        const auto has = [&](uint32_t a) { return std::binary_search(f.code.begin(), f.code.end(), a); };
        if (has(place)) leads.push_back(&f);
        else if (!code.empty() && f.code.front() <= code.back() && f.code.back() >= code.front() && std::any_of(code.begin(), code.end(), has)) shares.push_back(&f);
    }
    if (leads.empty()) leads = std::move(shares);
    if (leads.empty() && before) leads.push_back(before);
    if (leads.empty()) return unit.problem(fmt::format("{:08X}: a place to resume at, and no function that it can belong to", place));
    for (Function* f : leads) own(unit, *f, place);
}
}  // namespace

void find_resume_places(Discovery& found) {
    const Unit& unit = found.unit;
    const auto add = [&](uint32_t address, Start start) { if (is_code(unit, address)) found.add(address, start); };
    for (const uint32_t place : unit.options.resume) add(place, Start::Resume);
    const ExceptionCode code = find_exception_code(unit);
    for (const auto& [call, back] : code.setjmp_calls) add(back, Start::Resume);
    for (const uint32_t handler : code.handlers) add(handler, Start::Pointer);
    for (const Frame& f : read_frames(unit, code)) {
        set_aside(found, f.bytes);
        for (const uint32_t function : f.functions) add(function, Start::Pointer);
        for (const uint32_t place : f.places) add(place, Start::Resume);
    }
    ThrowTable thrown;
    for (const uint32_t t : code.throw_tables) {
        if (!read_throw_table(unit, t, thrown)) continue;
        set_aside(found, thrown.bytes);
        for (const uint32_t function : thrown.functions) add(function, Start::Pointer);
    }
}

void assign_resume_places(Unit& unit) {
    const ExceptionCode code = find_exception_code(unit);
    const std::vector<Frame> frames = read_frames(unit, code);
    std::map<uint32_t, std::set<uint32_t>> brings;      // an instruction -> the places that whoever has it owns
    std::set<uint32_t> alone = unit.options.resume;
    for (const auto& [call, back] : code.setjmp_calls) brings[call].insert(back);
    for (const Frame& f : frames) {
        for (const uint32_t site : f.sites) brings[site].insert(f.places.begin(), f.places.end());
        if (f.sites.empty()) alone.insert(f.places.begin(), f.places.end());
    }
    for (auto& [address, f] : unit.functions) {
        if (f.code.empty()) continue;
        for (auto b = brings.lower_bound(f.code.front()); b != brings.end() && b->first <= f.code.back(); ++b)
            if (std::binary_search(f.code.begin(), f.code.end(), b->first)) for (const uint32_t place : b->second) own(unit, f, place);
    }
    for (const Frame& f : frames) {
        for (const auto& [block, place] : f.inner) {
            const auto b = unit.functions.find(block);
            if (b == unit.functions.end() || !unit.functions.contains(place)) continue;
            b->second.resume.insert(place);
            b->second.funclet = true;
            unit.resume[place] = block;
        }
    }
    for (const uint32_t place : alone) if (!unit.resume.contains(place)) find_owner(unit, place);
    // Whatever else named it: who calls such a place through a pointer means the activation that it belongs to.
    for (const auto& [place, owner] : unit.resume) if (Function& f = unit.functions.at(place); f.start != Start::Entry) f.start = Start::Resume;
}

}  // namespace nue::legacy::x86::tool
