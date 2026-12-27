// Control flow followed from known starts: which bytes are instructions, what they call, jump to and name.
#include "analyse/passes.hpp"

#include <algorithm>

namespace nue::legacy::x86::tool {

Discovery::Discovery(Unit& u) : unit(u), cover(u.cover), tables(find_table_addresses(u.program)) {
    cover.clear();
    for (const Section& s : u.program.sections) {
        if (!s.execute) continue;
        cover[&s].resize(s.size, Unknown);
        steps_[&s] = std::make_unique<uint8_t[]>(s.size);
    }
    for (const auto& [begin, end] : u.options.data) mark(begin, end - begin, Data, Data);
    for (const auto& [at, table] : u.jump_tables) for (const auto& [begin, end] : table.bytes) mark(begin, end - begin, Data, Data);
}

Discovery::Cover Discovery::at(uint32_t address) const {
    const Section* s = unit.program.find(address);
    return s && s->execute ? Cover(cover.at(s)[address - s->address]) : Data;
}
void Discovery::mark(uint32_t address, uint32_t bytes, Cover first, Cover rest) {
    const Section* s = unit.program.find(address);
    if (!s || !s->execute) return;
    std::vector<uint8_t>& c = cover.at(s);
    for (uint32_t n = 0; n < bytes && address - s->address + n < c.size(); ++n) c[address - s->address + n] = n ? rest : first;
}
void Discovery::add(uint32_t address, Start start) {
    if (unit.options.host_functions.contains(address) || at(address) == Data) return;
    const auto [place, fresh] = starts.emplace(address, start);
    if (fresh) work.push_back(address);
    else if (start < place->second) place->second = start;
}

uint8_t* Discovery::step(uint32_t address) const {
    const Section* s = unit.program.find(address);
    return s && s->execute ? steps_.at(s).get() + (address - s->address) : nullptr;
}
bool Discovery::is_code(uint32_t address) const {
    if (!unit.program.executable(address) || unit.program.bytes(address, 1).empty()) return false;
    const Cover c = at(address);
    return c == Unknown || c == Begin;
}
void Discovery::arrive(uint32_t address, uint32_t from) {
    const auto [place, fresh] = arrivals.emplace(address, Arrival{from, false});
    if (!fresh && place->second.from != from) place->second.several = true;
    places_.push_back(address);
}
void Discovery::take(JumpTable table) {
    for (const auto& [begin, end] : table.bytes) mark(begin, end - begin, Data, Data);
    for (const uint32_t t : table.targets) arrive(t, table.at);
    const uint32_t at = table.at;
    unit.jump_tables[at] = std::move(table);
}

std::vector<Insn> Discovery::before(uint32_t address) const {
    std::vector<Insn> back;
    while (back.size() < 32) {
        const uint8_t* s = step(address);
        const auto jumped = arrivals.find(address);
        if (s && (*s & kLength)) address -= *s & kLength;
        else if (jumped != arrivals.end()) address = jumped->second.from;
        else break;
        back.push_back(unit.decoder->at(address));
    }
    std::reverse(back.begin(), back.end());
    return back;
}

void Discovery::follow() {
    for (;;) {
        if (!places_.empty()) {
            const uint32_t address = places_.back();
            places_.pop_back();
            run(address);
        } else if (!work.empty()) {
            places_.push_back(work.back());
            work.pop_back();
        } else if (!open_.empty()) {
            const uint32_t at = open_.back();
            open_.pop_back();
            if (std::optional<JumpTable> t = find_jump_table(*this, unit.decoder->at(at), before(at), true)) take(std::move(*t));
        } else return;
    }
}

// One straight run, up to where it leaves for good or meets what was followed before.
void Discovery::run(uint32_t address) {
    uint8_t length = 0;                                             // from the instruction before to this one, when that one goes on here
    bool called = false;                                            // it was a call
    uint32_t pushed = 0;                                            // or it pushed the address of code
    for (;;) {
        uint8_t* const s = step(address);
        if (!s || at(address) == Data || unit.options.host_functions.contains(address)) return;
        if (length && !(*s & kLength)) *s |= length;
        if (*s & kFollowed) return;
        const Insn i = unit.decoder->at(address);
        if (!i.valid) return;
        *s |= kFollowed;
        // Two instructions that overlap keep both their beginnings: a jump into the middle of one is legal, and rare.
        for (uint32_t n = 0; n < i.d.length; ++n) if (n == 0 || at(address + n) == Unknown) mark(address + n, 1, n ? Inside : Begin, Inside);
        if (i.mnemonic() == ZYDIS_MNEMONIC_INT3 && !called && goes_on(address)) unit.breakpoints.insert(address);
        note(i);

        const Flow f = unit.flow(i);
        switch (f.kind) {
        case Flow::Call: add(f.target, Start::Called); break;
        case Flow::Branch: arrive(f.target, address); break;
        case Flow::Jump: {
            arrive(f.target, address);
            // Compilers fill the space between functions with int3, and what they align inside one with instructions that do nothing.
            const std::span<const uint8_t> gap = unit.program.bytes(f.target - 1, 1);
            if (f.target % 16 == 0 && !gap.empty() && gap[0] == 0xCC && at(f.target - 1) == Unknown) add(f.target, Start::Called);
            return;
        }
        case Flow::IndirectJump:
            if (const auto known = unit.jump_tables.find(address); known != unit.jump_tables.end()) {
                for (const uint32_t t : known->second.targets) arrive(t, address);
            } else if (std::optional<JumpTable> t = find_jump_table(*this, i, before(address), false)) take(std::move(*t));
            else if (!is_absolute(i.op[0])) open_.push_back(address);
            return;
        case Flow::Return:
            if (pushed) add(pushed, Start::Tail);                   // push address; ret: a jump written in two instructions
            return;
        case Flow::Stop: return;
        case Flow::Next: case Flow::IndirectCall: break;
        }
        if (!f.next) return;
        called = f.kind == Flow::Call || f.kind == Flow::IndirectCall;
        pushed = i.mnemonic() == ZYDIS_MNEMONIC_PUSH && is_immediate(i.op[0]) && immediates.contains(uint32_t(i.op[0].imm.value.u)) ? uint32_t(i.op[0].imm.value.u) : 0;
        length = uint8_t(f.next - address);
        address = f.next;
    }
}

// The addresses an instruction names.
void Discovery::note(const Insn& i) {
    const ZydisMnemonic m = i.mnemonic();
    const unsigned count = i.operands();
    if (count && (m == ZYDIS_MNEMONIC_PUSH || (m == ZYDIS_MNEMONIC_MOV && i.op[0].size == 32)) && is_immediate(i.op[count - 1])) {
        const uint32_t v = uint32_t(i.op[count - 1].imm.value.u);
        if (unit.program.executable(v)) immediates.insert(v);
    }
    if (m == ZYDIS_MNEMONIC_LEA && is_absolute(i.op[1]) && unit.program.executable(uint32_t(i.op[1].mem.disp.value))) immediates.insert(uint32_t(i.op[1].mem.disp.value));     // written by hand
    for (unsigned n = 0; n < count; ++n) {
        const ZydisDecodedOperand& o = i.op[n];
        if (!is_memory(o) || o.mem.type != ZYDIS_MEMOP_TYPE_MEM || o.mem.segment == ZYDIS_REGISTER_FS || o.mem.segment == ZYDIS_REGISTER_GS) continue;
        const uint32_t v = uint32_t(o.mem.disp.value);
        const bool jump = i.d.meta.category == ZYDIS_CATEGORY_UNCOND_BR;
        if (i.d.meta.category == ZYDIS_CATEGORY_CALL || (jump && o.mem.index == ZYDIS_REGISTER_NONE)) {      // jumps through arrays are jump_tables.cpp's
            const bool array = o.mem.index == ZYDIS_REGISTER_NONE || o.mem.scale == 4;                      // a variable that has a function from the beginning is an array of one
            if (o.mem.base == ZYDIS_REGISTER_NONE && array && unit.program.find(v) && !unit.imports.contains(v)) arrays.insert(v);
        } else if (i.d.meta.category != ZYDIS_CATEGORY_UNCOND_BR && unit.program.executable(v)) read.insert(v);
    }
}

// An int3 that something runs into is a breakpoint with the rest of the function behind it, or the padding behind a function that ends in a call which does not come
// back. Padding goes up to the next multiple of 16.
bool Discovery::goes_on(uint32_t address) const {
    for (int n = 0;; ++address, ++n) {
        const std::span<const uint8_t> b = unit.program.bytes(address, 1);
        if (b.empty() || n > 16) return false;
        if (b[0] != 0xCC) break;
    }
    if (address % 16 == 0) return false;
    for (int n = 0; n < 4; ++n) {
        if (!is_code(address)) return false;
        const Insn i = unit.decoder->at(address);
        if (!i.valid) return false;
        const Flow f = unit.flow(i);
        if (f.kind == Flow::Jump || f.kind == Flow::IndirectJump || f.kind == Flow::Return || f.kind == Flow::Stop || !f.next) return true;
        address = f.next;
    }
    return true;
}

}  // namespace nue::legacy::x86::tool
