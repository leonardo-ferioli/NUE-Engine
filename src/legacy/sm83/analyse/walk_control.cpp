// Where control goes from one instruction, and what it takes along.
#include "analyse/walk.hpp"

#include <algorithm>

namespace nue::legacy::sm83::recomp {

// ---- instructions that go on in the line
bool Walk::plain(Location& at, const isa::Instruction& i, State& x, Line& line, bool send) {
    if (i.opcode == 0x76 && x.ime == 0) {
        // HALT with interrupts off and one that waits: it does not sleep, and the first byte behind it is read twice. So what follows an instruction of two bytes there begins inside of it.
        const Value *wanted = x.cell(0xFFFF), *waiting = x.cell(0xFF0F);
        const Location behind{at.window, at.bank, i.next()}, inside{at.window, at.bank, uint16_t(i.next() + 1)};
        if (wanted && waiting && wanted->number() && waiting->number() && (wanted->n() & waiting->n() & 0x1F) && inside.address >> 14 == at.window && rom_.decode(behind).length > 1) {
            go(at, inside, Found::jump, Strength::assumed, x, send);
        }
    }
    if (i.opcode == 0x21) {
        line.constant = i.operand;
        line.since_constant = 0;
    }
    if ((i.opcode & 0xFFCF) == 0xC5) line.since_push = 0;                              // PUSH
    line.compared = i.opcode == 0xFE || i.opcode == 0xA7 || i.opcode == 0xB7;          // CP n8, AND A,A, OR A,A
    line.with = x.r[reg::a];
    line.number = i.opcode == 0xFE ? uint8_t(i.operand) : uint8_t(0);
    Write w;
    step(sight(at, x), x, i, &w);
    written(at, w, x);
    return next(at, i.next(), x, line, Strength::sure, send);
}

void Walk::written(const Location& at, const Write& w, State& x) {
    if (!w.there || !w.known) return;
    if (w.address >= 0x8000) return stored(at, w.address, x);
    const Register which = rom_.selected_by(w.address);
    if (which == Register::none) return;
    x.mapper[size_t(which)] = w.value;
    x.several.clear();
    if (at.window == 0 || shown_bank(rom_, x, 1) >= 0) return;
    note({at, at}, false, "it changes the bank that it runs from, and nobody knows to which one");
    show(rom_, x, at);                                             // or to the same one, as far as anybody can go on here
}

// Two cells side by side that hold an address.
void Walk::stored(const Location& at, uint16_t address, const State& x) {
    for (unsigned cell = address - 1u; cell <= address; ++cell) {
        const Value *low = x.cell(uint16_t(cell)), *high = x.cell(uint16_t(cell + 1));
        if (!low || !high || !low->number() || !high->number()) continue;
        const int bank = at.window == 1 ? int(at.bank) : shown_bank(rom_, x, 1);
        pointers_.stored(uint16_t(cell), uint16_t(high->n() << 8 | low->n()), bank, at);
    }
}

// ---- jumps
bool Walk::jump(Location& at, const isa::Instruction& i, State& x, const Line& line, bool send) {
    const bool conditional = (i.flags & isa::kConditional) != 0;
    const unsigned condition = i.opcode >> 3 & 3;                  // NZ Z NC C
    State taken = x;
    if (conditional && line.compared && condition < 2) decide(condition == 0 ? x : taken, condition == 0 ? taken : x, line.with, line.number, fresh_at(at));
    const std::vector<Location> there = to({at, at}, i.target(), taken, Found::jump, Strength::sure, send);
    if (there.size() == 1 && graph_.find(at)) through(at, there[0], taken, false, send);
    if (i.opcode == 0xC3 && graph_.find(at)) tables_.row(*this, at);
    if (!conditional) {
        if (graph_.find(at)) pushed_return(at, taken, line, send);
        return false;
    }
    return next(at, i.next(), x, line, Strength::sure, send);
}

bool Walk::call(Location& at, const isa::Instruction& i, State& x, const Line& line, bool send) {
    const bool conditional = (i.flags & isa::kConditional) != 0;
    const unsigned condition = i.opcode >> 3 & 3;
    State past = x;                                                // of the way that does not call
    if (conditional && line.compared && condition < 2) decide(condition == 0 ? past : x, condition == 0 ? x : past, line.with, line.number, fresh_at(at));
    // Where it returns to is not told: a routine that takes it from the stack is looked at from here (through()), and with a number for it the ways that are not taken with this caller's data would lead into the data.
    State inside = x;
    inside.push({some(fresh_at(at) | kStackSlot), some(fresh_at(at) | (kStackSlot + 1)), true});
    const std::vector<Location> there = to({at, at}, i.target(), inside, Found::call, Strength::sure, send);
    if (!graph_.find(at)) return false;
    Outcome o;
    if (there.size() == 1) o = through(at, there[0], x, true, send);
    else clobber(x, fresh_at(at));
    if (!graph_.find(at)) return false;
    if (shown_bank(rom_, x, at.window) < 0) show(rom_, x, at);     // code in the window itself: its own bank, or it could not go on

    if (o.returns && o.arguments) {
        const Location behind{at.window, at.bank, i.next()};
        if (unsigned(behind.address) + o.arguments <= (at.window + 1u) * 0x4000 - 1) {
            graph_.set_arguments(at, behind, o.arguments);
            go(at, {at.window, at.bank, uint16_t(behind.address + o.arguments)}, Found::inline_arguments, Strength::assumed, x, send);
        }
        o.returns = false;                                         // not to the next instruction
    }
    if (!conditional) return o.returns && next(at, i.next(), x, line, Strength::assumed, send);
    if (o.returns) join(x, past, fresh_at(at), rom_);
    else x = past;
    return next(at, i.next(), x, line, Strength::sure, send);
}

bool Walk::come_back(Location& at, const isa::Instruction& i, State& x, const Line& line, bool send) {
    const bool conditional = (i.flags & isa::kConditional) != 0;
    const unsigned condition = i.opcode >> 3 & 3;
    State stays = x;
    if (conditional && line.compared && condition < 2) decide(condition == 0 ? stays : x, condition == 0 ? x : stays, line.with, line.number, fresh_at(at));
    if (!x.odd && !x.stack.empty() && !x.stack.back().called) {    // an address that the program put there itself
        const Slot top = x.stack.back();
        x.stack.pop_back();
        if (i.opcode == 0xD9) x.ime = 1;
        indirect({at, at}, top.high, top.low, x, Found::pointer, send, nullptr);
    }
    if (!conditional) return false;
    x = std::move(stays);
    return next(at, i.next(), x, line, Strength::sure, send);
}

// Goes to an address that is a number: the bank follows from where the jump is and from what the mapper shows then.
std::vector<Location> Walk::to(const Origin& origin, uint16_t address, const State& x, Found how, Strength least, bool send) {
    std::vector<Location> there;
    const Location site = origin.site, jump = origin.jump;
    const auto add = [&](const Location& to, Strength strength, Found found) {
        if (graph_.find(site) && go(site, to, found, std::max(strength, least), x, send)) there.push_back(to);
    };
    const unsigned window = address >> 14;
    if (window > 1) {
        pointers_.used(uint16_t(address + 1), origin, shown_banks(rom_, x));                         // it may be a JP that the program writes there; also when a trace has it, which does not say where it goes
        for (const RamCode& c : config_.ram_code) if (address >= c.address && size_t(address - c.address) < c.bytes.size()) return there;            // the configuration has the code
        note(origin, false, "it goes to memory, to " + hex(address, 4));
        return there;
    }
    if (window == jump.window) {
        add({uint8_t(window), jump.bank, address}, Strength::sure, how);
        if (least == Strength::guess) note(origin, !there.empty(), "it goes to " + hex(address, 4) + ", where there is no code");
        return there;
    }
    if (window == 0) {
        add({0, uint16_t(std::max(shown_bank(rom_, x, 0), 0)), address}, rom_.low_window_changes() ? Strength::assumed : Strength::sure, how);
        if (least == Strength::guess) note(origin, !there.empty(), "it goes to " + hex(address, 4) + ", where there is no code");
        return there;
    }
    if (how == Found::call) how = Found::far_call;
    const std::vector<uint16_t> banks = shown_banks(rom_, x);
    if (banks.empty()) {
        for (uint16_t bank : tables_.interfaces(address)) add({1, bank, address}, Strength::guess, how);
        note(origin, !there.empty(), "nobody knows which bank is at 4000");
        return there;
    }
    std::string list;
    for (uint16_t bank : banks) {
        add({1, bank, address}, rom_.banks() == 2 ? Strength::sure : Strength::guess, how);
        list += (list.empty() ? "" : ", ") + hex(bank, 2);
    }
    note(origin, !there.empty(), "bank " + list + " is at 4000 then, as far as anybody can tell, and has no code at " + hex(address, 4));
    return there;
}

// Goes to what two registers, or two bytes on the stack, hold.
bool Walk::indirect(const Origin& origin, const Value& high, const Value& low, const State& x, Found how, bool send, const Line* line) {
    const Expression e = word(high, low);
    if (e.number()) return !to(origin, e.offset, x, how, Strength::guess, send).empty();

    const bool loaded = high.kind == Value::Kind::loaded && low.kind == Value::Kind::loaded;
    if (loaded && high.e.number() && low.e.number() && low.e.offset >= 0x8000 && high.e.offset == low.e.offset + 1) {
        const std::vector<uint16_t> banks = origin.jump.window == 1 ? std::vector<uint16_t>{origin.jump.bank} : shown_banks(rom_, x);
        pointers_.used(low.e.offset, origin, banks);
        note(origin, false, "it goes to the address in memory at " + hex(low.e.offset, 4) + ", and no code is known whose address is stored there");
        return true;
    }

    bool table = false;
    for (const Shape& s : tables_.shapes(high, low, x.mapper[size_t(Register::low)], x, origin.jump)) table = tables_.add(*this, s, origin) || table;
    if (table) return true;

    // Into a row of jumps, or of instructions that are all alike: the first one. The others are its neighbours. The address has to be one that the program loads: a pointer that was moved along has the same form.
    if (!loaded && e.base == Base::none && e.offset >= 0x0150 && e.offset < 0x8000) {
        const unsigned window = e.offset >> 14;
        const int bank = window == origin.jump.window ? int(origin.jump.bank) : shown_bank(rom_, x, window);
        if (bank >= 0 && graph_.points_at({uint8_t(window), uint16_t(bank), e.offset}) && !to(origin, e.offset, x, how, Strength::guess, send).empty()) return true;
    }

    // An address was loaded a few instructions before, and whatever lies between is not understood. Two entries that lead to code are taken for a sign that it is a table.
    if (line && line->since_constant <= limits_.constant_distance && sensible(line->constant) && line->constant >> 14 == origin.jump.window) {
        Shape s;
        s.where = {origin.jump.window, origin.jump.bank, line->constant};
        s.banks = origin.jump.window == 1 ? std::vector<uint16_t>{origin.jump.bank} : shown_banks(rom_, x);
        s.least = 2;
        if (tables_.add(*this, s, origin)) return true;
    }
    note(origin, false, "nobody knows the address that it goes to");
    return false;
}

// LD HL,back; PUSH HL and then a jump: what is jumped to returns there.
void Walk::pushed_return(const Location& at, const State& x, const Line& line, bool send) {
    if (line.since_push > limits_.push_distance || x.odd || x.stack.empty() || x.stack.back().called) return;
    const Expression e = word(x.stack.back().high, x.stack.back().low);
    if (!e.number() || !sensible(e.offset) || e.offset < 0x0068) return;
    State after = x;
    after.stack.pop_back();
    clobber(after, fresh_at(at));
    const unsigned window = e.offset >> 14;
    std::vector<uint16_t> banks;
    if (window == at.window) banks = {at.bank};
    else if (window == 0) banks = {uint16_t(std::max(shown_bank(rom_, x, 0), 0))};
    else banks = shown_banks(rom_, x);
    for (uint16_t bank : banks) if (graph_.find(at)) go(at, {uint8_t(window), bank, e.offset}, Found::pointer, Strength::guess, after, send);
}

// ---- what a routine does with what it gets here (routine.hpp)
Walk::Outcome Walk::through(const Location& at, const Location& routine, State& x, bool called, bool send) {
    const Summary& s = routines_.of(routine);
    const uint16_t behind = graph_.find(at)->instruction.next();
    const Sight here = sight(at, x);
    const Caller caller(here, x, at, called ? int(behind) : -1);
    for (const Transfer& t : s.transfers) {
        transfer(at, t, caller, called, send);
        if (!graph_.find(at)) return {false, 0};
    }
    for (const Origin& o : s.exits) settled_.insert({o.jump, o.site});
    if (!called) return {};

    Outcome o{s.returns, s.arguments > 0 ? unsigned(s.arguments) : 0u};
    const InlineArguments* given = nullptr;
    for (const InlineArguments& a : config_.inline_arguments) if (a.routine == routine) given = &a;
    if (given) o = {true, given->bytes};
    else if (s.returns && s.arguments < 0) {
        o.returns = false;
        for (unsigned n = 0; s.terminator >= 0 && n < limits_.text && (behind & 0x3FFFu) + n < 0x4000; ++n) {
            if (rom_.byte({at.window, at.bank, uint16_t(behind + n)}) != s.terminator) continue;
            o = {true, n + 1};
            break;
        }
        note({at, at}, o.returns, "the routine that it calls takes bytes from behind the CALL, and nobody knows how many");
    }

    State after = caller.outcome(s.after, true);
    x = std::move(after);
    for (const Cell& c : s.after.cells) stored(at, c.address, x);
    return o;
}

// Whether a value of a routine can be another one for every caller.
static bool depends(const Value& v) {
    if (v.kind == Value::Kind::loaded && v.e.number()) return v.e.offset >= 0x8000 && v.bank == 0;
    return v.e.base != Base::none || (v.e.scale != 0 && v.e.index <= kEntryRegisters);
}

void Walk::transfer(const Location& at, const Transfer& t, const Caller& caller, bool called, bool send) {
    const Value high = caller.value(t.high), low = caller.value(t.low);
    State x = caller.outcome(t.state, false);
    x.stack.clear();
    x.push({some(fresh_at(at) | kStackSlot), some(fresh_at(at) | (kStackSlot + 1)), true});
    // What does not depend on who asks is seen where the jump is, and so is what is not known here either. An address at 4000 depends on it when the bank does.
    const Value& bank = t.state.mapper[size_t(Register::low)];
    if (t.high.number() && t.low.number()) {
        if (shown_bank(rom_, t.state, 1) >= 0 || (!bank.number() && x.mapper[size_t(Register::low)] == bank)) return;
    } else if ((!depends(t.high) && !depends(t.low)) || (high == t.high && low == t.low)) return;

    const Origin origin{at, t.at};
    const bool from_table = t.low.kind == Value::Kind::loaded && t.low.e.scale != 0;
    const Found how = from_table ? Found::table : called ? Found::call : Found::jump;
    bool good = indirect(origin, high, low, x, how, send, nullptr);
    if (!graph_.find(at)) return;
    if (from_table && low.number()) {
        // One entry was chosen here. The others are there for somebody.
        State any = x;
        if (bank.kind != Value::Kind::kept) any.mapper[size_t(Register::low)] = caller.value(bank, true);
        for (const Shape& s : tables_.shapes(caller.value(t.high, true), caller.value(t.low, true), any.mapper[size_t(Register::low)], any, t.at)) good = tables_.add(*this, s, origin) || good;
    }
    if (good) for (const Location& l : t.through) settled_.insert({t.at, l});
}

}  // namespace nue::legacy::sm83::recomp
