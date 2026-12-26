// From an entry point to functions. First every start is found, following control flow from the known ones; then each function's body is what can be reached from its
// start without entering a strong start of another.
#include "analyse/passes.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <fstream>
#include <unordered_set>

namespace nue::legacy::x86::tool {

bool open_program(Unit& unit, std::string* error) {
    if (!load(unit.options.program, unit.program, error)) return false;
    unit.decoder = std::make_unique<Decoder>(unit.program);
    for (const ImportSlot& i : unit.program.imports) unit.imports[i.slot] = &i;
    unit.jump_tables = unit.options.jump_tables;
    return true;
}

bool Unit::is_data(uint32_t address) const {
    for (const auto& [begin, end] : options.data) if (address >= begin && address < end) return true;
    return false;
}

Flow Unit::flow(const Insn& i) const {
    Flow f = decoder->flow(i);
    if (f.kind == Flow::Call && options.no_return.contains(f.target)) f.next = 0;
    if ((f.kind == Flow::IndirectCall || f.kind == Flow::IndirectJump) && is_absolute(i.op[0])) {
        const auto slot = imports.find(uint32_t(i.op[0].mem.disp.value));
        if (slot != imports.end() && !slot->second->returns) f.next = 0;
    }
    return f;
}

Discovery::Discovery(Unit& u) : unit(u) {
    for (const Section& s : u.program.sections) if (s.execute) cover[&s].resize(s.size, Unknown);
    for (const auto& [begin, end] : u.options.data) mark(begin, end - begin, Data, Data);
}
Discovery::Cover Discovery::at(uint32_t address) const {
    const Section* s = unit.program.find(address);
    return s && s->execute ? Cover(cover.at(s)[address - s->address]) : Data;
}
void Discovery::mark(uint32_t address, uint32_t bytes, Cover first, Cover rest) {
    const Section* s = unit.program.find(address);
    if (!s || !s->execute) return;
    std::vector<uint8_t>& c = cover[s];
    for (uint32_t n = 0; n < bytes && address - s->address + n < c.size(); ++n) c[address - s->address + n] = n ? rest : first;
}
void Discovery::add(uint32_t address, Start start) {
    if (unit.options.host_functions.contains(address) || at(address) == Data) return;
    const auto [place, fresh] = starts.emplace(address, start);
    if (fresh) work.push_back(address);
    else if (start < place->second) place->second = start;
}

void Discovery::follow() {
    std::unordered_set<uint32_t> seen;                              // starts of straight runs already followed
    while (!work.empty()) {
        std::vector<uint32_t> places{work.back()};
        work.pop_back();
        while (!places.empty()) {
            uint32_t address = places.back();
            places.pop_back();
            std::vector<Insn> run;
            while (seen.insert(address).second) {
                const Insn i = unit.decoder->at(address);
                if (!i.valid || at(address) == Data) break;
                if (at(address) != Begin) mark(address, i.d.length, Begin, Inside);
                run.push_back(i);
                if (run.size() > 64) run.erase(run.begin(), run.begin() + 32);
                const Flow f = unit.flow(i);
                if (f.kind == Flow::Call) add(f.target, Start::Called);
                if (f.kind == Flow::Jump || f.kind == Flow::Branch) places.push_back(f.target);
                if (f.kind == Flow::IndirectJump) {
                    auto table = unit.jump_tables.find(address);
                    if (table == unit.jump_tables.end()) {
                        std::optional<JumpTable> t = find_jump_table(unit, i, run);
                        if (!t) break;
                        table = unit.jump_tables.emplace(address, std::move(*t)).first;
                    }
                    places.insert(places.end(), table->second.targets.begin(), table->second.targets.end());
                }
                if (f.kind == Flow::Jump || f.kind == Flow::IndirectJump || f.kind == Flow::Return || f.kind == Flow::Stop || f.next == 0) break;
                address = f.next;
            }
        }
    }
}

namespace {
// The instructions reachable from the entry, and the places that something jumps to.
void find_body(Unit& unit, Function& f) {
    const auto foreign = [&](uint32_t address) {
        if (address == f.entry) return false;
        const Function* other = unit.function_at(address);
        return (other && is_strong(other->start)) || unit.options.host_functions.contains(address);
    };
    std::unordered_set<uint32_t> seen;
    std::vector<uint32_t> places{f.entry};
    const auto jump = [&](uint32_t target) {
        if (foreign(target)) return;                                // a tail call
        f.labels.insert(target);
        places.push_back(target);
    };
    while (!places.empty()) {
        uint32_t address = places.back();
        places.pop_back();
        while (!foreign(address) && seen.insert(address).second) {
            const Insn i = unit.decoder->at(address);
            f.code.push_back(address);                              // also a place without an instruction: the code stops there and says so
            if (!i.valid) break;
            const Flow flow = unit.flow(i);
            if (flow.kind == Flow::Jump || flow.kind == Flow::Branch) jump(flow.target);
            if (flow.kind == Flow::IndirectJump)
                if (const auto table = unit.jump_tables.find(address); table != unit.jump_tables.end()) for (const uint32_t t : table->second.targets) jump(t);
            if (flow.kind == Flow::Jump || flow.kind == Flow::IndirectJump || flow.kind == Flow::Return || flow.kind == Flow::Stop || flow.next == 0) break;
            address = flow.next;
            if (seen.contains(address)) f.labels.insert(address);   // runs into code that comes earlier in the text
        }
    }
    std::sort(f.code.begin(), f.code.end());
    // What follows an instruction in the text is not always what follows it in the program (an overlapping decode, the byte after int 2Dh).
    for (size_t n = 0; n < f.code.size(); ++n) {
        const Insn i = unit.decoder->at(f.code[n]);
        if (!i.valid) continue;
        const Flow flow = unit.flow(i);
        if (flow.next && flow.kind != Flow::Jump && flow.kind != Flow::IndirectJump && flow.kind != Flow::Return && flow.kind != Flow::Stop &&
            (n + 1 == f.code.size() || f.code[n + 1] != flow.next) && seen.contains(flow.next)) f.labels.insert(flow.next);
    }
    if (!f.code.empty() && f.code.front() != f.entry) f.labels.insert(f.entry);
}
}  // namespace

void find_functions(Unit& unit) {
    Discovery found(unit);
    found.add(unit.program.entry, Start::Entry);
    for (const uint32_t f : unit.program.functions) found.add(f, Start::Configured);
    for (const auto& [address, size] : unit.options.functions) found.add(address, Start::Configured);
    if (!unit.options.seen.empty()) {
        std::ifstream seen(unit.options.seen);
        for (std::string line; std::getline(seen, line);) if (const uint32_t a = uint32_t(std::strtoul(line.c_str(), nullptr, 16))) found.add(a, Start::Configured);
    }
    found.follow();
    for (size_t before = 0; before != found.starts.size();) {       // each pass may name code that names more
        before = found.starts.size();
        find_resume_places(found);
        found.follow();
        if (unit.options.pointers) seed_pointers(found);
        found.follow();
    }
    if (unit.options.gaps) seed_gaps(found);
    found.follow();

    for (const auto& [address, start] : found.starts) {
        Function& f = unit.functions[address];
        f.entry = address;
        f.start = start;
        f.name = fmt::format("{}_{:08X}", unit.program.name, address);
    }
    for (auto& [address, f] : unit.functions) find_body(unit, f);
    assign_resume_places(unit);
}

}  // namespace nue::legacy::x86::tool
