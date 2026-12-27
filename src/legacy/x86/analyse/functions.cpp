// From an entry point to functions. First every start is found: what control flow reaches from the known ones, then what only data names, then what nothing names. Then each
// function's body is what can be reached from its start without entering a strong start of another.
#include "analyse/passes.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>

namespace nue::legacy::x86::tool {

bool open_program(Unit& unit, std::string* error) {
    if (!load(unit.options.program, unit.program, error)) return false;
    unit.decoder = std::make_unique<Decoder>(unit.program);
    return true;
}

bool Unit::is_data(uint32_t address) const {
    const Section* s = program.find(address);
    const auto c = s && s->execute ? cover.find(s) : cover.end();
    return c != cover.end() && c->second[address - s->address] == Discovery::Data;
}

Flow Unit::flow(const Insn& i) const {
    Flow f = decoder->flow(i);
    if (f.kind == Flow::Call && (no_return.contains(f.target) || options.no_return.contains(f.target))) f.next = 0;
    if ((f.kind == Flow::IndirectCall || f.kind == Flow::IndirectJump) && is_absolute(i.op[0])) {
        const auto slot = imports.find(uint32_t(i.op[0].mem.disp.value));
        if (slot != imports.end() && !slot->second->returns) f.next = 0;
    }
    if (f.kind == Flow::Stop && i.valid && i.mnemonic() == ZYDIS_MNEMONIC_INT3 && breakpoints.contains(i.address)) f.kind = Flow::Next;
    return f;
}

namespace {
// The instructions reachable from the entry, and the places that something jumps to. `exits`: where the function leaves to other than by calls.
void find_body(Unit& unit, Function& f, std::vector<uint32_t>* exits = nullptr) {
    const auto given = unit.options.functions.find(f.entry);
    const uint32_t size = given == unit.options.functions.end() ? 0 : given->second;
    const auto foreign = [&](uint32_t address) {
        if (address == f.entry) return false;
        if (unit.options.host_functions.contains(address) || unit.is_data(address)) return true;
        if (size) return address - f.entry >= size;
        const Function* other = unit.function_at(address);
        return other && is_strong(other->start);
    };
    const auto leaves = [&](uint32_t from, uint32_t to, bool called) {
        if (exits) exits->push_back(to);
        // Behind a call it only means that the call does not come back. Of a function that was guessed it says nothing at all.
        else if (!called && is_strong(f.start) && unit.is_data(to)) unit.problem(fmt::format("{:08X}: goes on at {:08X}, which is data", from, to));
    };
    std::unordered_set<uint32_t> seen;
    std::vector<uint32_t> places{f.entry};
    std::vector<std::pair<uint32_t, uint32_t>> falls;               // an instruction, and where it goes on
    const auto jump = [&](uint32_t from, uint32_t target) {
        if (foreign(target)) return leaves(from, target, false);    // a tail call
        f.labels.insert(target);
        places.push_back(target);
    };
    while (!places.empty()) {
        uint32_t address = places.back();
        places.pop_back();
        while (seen.insert(address).second) {
            const Insn i = unit.decoder->at(address);
            f.code.push_back(address);                              // also a place without an instruction: the code stops there and says so
            if (!i.valid) break;
            const Flow flow = unit.flow(i);
            if (flow.kind == Flow::Jump || flow.kind == Flow::Branch) jump(address, flow.target);
            if (flow.kind == Flow::IndirectJump)
                if (const auto table = unit.jump_tables.find(address); table != unit.jump_tables.end()) for (const uint32_t t : table->second.targets) jump(address, t);
            if (flow.kind == Flow::Jump || flow.kind == Flow::IndirectJump || flow.kind == Flow::Return || flow.kind == Flow::Stop || flow.next == 0) break;
            falls.emplace_back(address, flow.next);
            if (foreign(flow.next)) {
                leaves(address, flow.next, flow.kind == Flow::Call || flow.kind == Flow::IndirectCall);
                break;
            }
            // Runs into code that comes earlier in the text; or a breakpoint, whose translation jumps over what the machine makes of it.
            if (seen.contains(flow.next) || i.mnemonic() == ZYDIS_MNEMONIC_INT3) f.labels.insert(flow.next);
            address = flow.next;
        }
    }
    std::sort(f.code.begin(), f.code.end());
    // What follows an instruction in the text is not always what follows it in the program (an overlapping decode, the byte after int 2Dh).
    for (const auto& [address, next] : falls) {
        const auto n = std::upper_bound(f.code.begin(), f.code.end(), address);
        if ((n == f.code.end() || *n != next) && seen.contains(next)) f.labels.insert(next);
    }
    if (!f.code.empty() && f.code.front() != f.entry) f.labels.insert(f.entry);
}

// A function that was given a size ends there: where it jumps to from inside has to be a function of its own.
void seed_exits(Discovery& found) {
    for (const auto& [entry, size] : found.unit.options.functions) {
        if (!size || !found.starts.contains(entry)) continue;
        Function f;
        f.entry = entry;
        std::vector<uint32_t> exits;
        find_body(found.unit, f, &exits);
        for (const uint32_t e : exits) found.add(e, Start::Tail);
    }
}

// Everything that can be found with what is known of functions that do not come back. False: there are more of those, and what was followed behind their calls was not code.
bool discover(Discovery& found, bool last) {
    Unit& unit = found.unit;
    found.add(unit.program.entry, Start::Entry);
    for (const uint32_t f : unit.program.functions) found.add(f, Start::Configured);
    for (const auto& [address, size] : unit.options.functions) {
        const auto why = unit.options.found.find(address);
        found.add(address, why == unit.options.found.end() ? Start::Configured : why->second);
    }
    if (!unit.options.seen.empty()) {
        std::ifstream seen(unit.options.seen);
        for (std::string line; std::getline(seen, line);) if (const uint32_t a = uint32_t(std::strtoul(line.c_str(), nullptr, 16))) found.add(a, Start::Seen);
    }
    found.follow();
    if (!last && find_no_return(found)) return false;
    for (size_t before = 0; before != found.starts.size();) {       // each pass may name code that names more
        before = found.starts.size();
        find_resume_places(found);
        found.follow();
        if (unit.options.pointers) seed_pointers(found);
        found.follow();
        review_jump_tables(found);
        found.follow();
        if (unit.options.gaps && before == found.starts.size()) seed_gaps(found);       // what nothing names, when everything that something names is known
        found.follow();
        if (unit.options.pointers && before == found.starts.size()) seed_late_pointers(found);
        found.follow();
    }
    seed_exits(found);
    found.follow();
    return last || !find_no_return(found);
}
}  // namespace

void find_functions(Unit& unit) {
    unit.imports.clear();
    for (const ImportSlot& i : unit.program.imports) unit.imports[i.slot] = &i;
    unit.no_return = unit.options.no_return;
    const size_t problems = unit.problems.size();
    std::map<uint32_t, Start> starts;
    constexpr int kRounds = 12;                                     // each one knows more functions that do not come back. Two or three do for a game
    for (int round = 1;; ++round) {
        unit.jump_tables = unit.options.jump_tables;
        unit.breakpoints.clear();
        unit.resume.clear();
        unit.problems.resize(problems);
        Discovery found(unit);
        if (!discover(found, round == kRounds)) continue;
        starts = std::move(found.starts);
        break;
    }
    // Rounds that took data for code named functions that are none.
    std::erase_if(unit.no_return, [&](uint32_t f) { return !starts.contains(f) && !unit.options.no_return.contains(f); });

    unit.functions.clear();
    for (const auto& [address, start] : starts) {
        Function& f = unit.functions[address];
        f.entry = address;
        f.start = start;
        f.name = fmt::format("{}_{:08X}", unit.program.name, address);
    }
    for (auto& [address, f] : unit.functions) find_body(unit, f);
    assign_resume_places(unit);

    // What the configuration says and the program does not bear out was meant for another program.
    for (const auto& [address, size] : unit.options.functions)
        if (!starts.contains(address) && !unit.options.host_functions.contains(address)) unit.problem(fmt::format("{:08X}: [[function]] names it, and there is no code", address));
    for (const auto& [at, table] : unit.options.jump_tables)
        if (unit.decoder->flow(unit.decoder->at(at)).kind != Flow::IndirectJump) unit.problem(fmt::format("{:08X}: [[jump_table]] names it, and there is no jump through a register or memory", at));
}

}  // namespace nue::legacy::x86::tool
