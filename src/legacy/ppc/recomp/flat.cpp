// Flat functions: hand-written code, landing pads, a bctr nobody could resolve. In them LR and CTR may lead to any place, so blr is not `return`:
//
//   - a call to an address inside is a jump, with LR written; every register stays in the context;
//   - blr and bctr go to a switch at the end of the function, over the places that LR and CTR can hold (flat_places): the address after each branch, the targets
//     of branches, and what the code makes with lis and addi, or with the address that bl .+4 gives;
//   - any other address is the caller's, where the function returns, or another function's, which it goes on in through the table;
//   - the function may be entered at its `entries`, which have slots in the table: ctx.target says where, once.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {

// Addresses made by the code, read in the order it lies in memory. Too many places cost a label each and no more, so nothing is forgotten at a branch.
class Made {
public:
    Made(const Unit& u) : unit_(u) {}
    // The new value of the register that i writes, when it is known.
    bool step(const Insn& i, uint32_t& value) {
        switch (i.op) {
            case Op::addi: return i.ra() == 0 ? set(i, i.rd(), uint32_t(i.simm()), value) : from(i, i.ra(), i.rd(), [&](uint32_t v) { return v + uint32_t(i.simm()); }, value);
            case Op::addis: return i.ra() == 0 ? set(i, i.rd(), i.uimm() << 16, value) : from(i, i.ra(), i.rd(), [&](uint32_t v) { return v + (i.uimm() << 16); }, value);
            case Op::ori: return from(i, i.rd(), i.ra(), [&](uint32_t v) { return v | i.uimm(); }, value);
            case Op::oris: return from(i, i.rd(), i.ra(), [&](uint32_t v) { return v | i.uimm() << 16; }, value);
            case Op::or_: return i.rd() == i.rb() && from(i, i.rd(), i.ra(), [](uint32_t v) { return v; }, value);
            case Op::mfspr: return i.spr() == 8 && lr_ != 0 && set(i, i.rd(), lr_, value);
            default: return false;
        }
    }
    void called(uint32_t next) { lr_ = next; }
private:
    bool set(const Insn& i, uint32_t to, uint32_t v, uint32_t& value) {
        known_[to] = !unit_.linked.contains(i.address);
        value_[to] = value = v;
        return known_[to];
    }
    template <class F> bool from(const Insn& i, uint32_t source, uint32_t to, F f, uint32_t& value) { return known_[source] && set(i, to, f(value_[source]), value); }
    const Unit& unit_;
    uint32_t value_[32] = {}, lr_ = 0;
    bool known_[32] = {};
};
}  // namespace

std::set<uint32_t> flat_places(const Unit& u, const Function& f) {
    std::set<uint32_t> places = f.entries;
    places.insert(f.address);
    const auto add = [&](uint32_t address) { if (address - f.address < f.size && (address & 3) == 0) places.insert(address); };
    Made made(u);
    for (uint32_t at = f.address; at < f.address + f.size; at += 4) {
        const Insn i = u.insn(at);
        if (uint32_t value = 0; made.step(i, value)) add(value);
        const bool direct = i.op == Op::b || i.op == Op::bc;
        if (!direct && i.op != Op::bclr && i.op != Op::bcctr) continue;
        if (u.insn(at + 4).op != Op::invalid) add(at + 4);                          // not a table behind a bctr
        if (direct && !u.linked.contains(at)) add(u.branch_target(i));
        if (i.link()) made.called(at + 4);
        if (const auto t = u.jump_tables.find(at); t != u.jump_tables.end()) for (const uint32_t to : t->second.labels) add(to);
    }
    return places;
}

void flat_begin(Emitter& e) {
    const bool jumps = e.jumps || e.calls_inside, entered = !e.fn.entries.empty();
    if (entered) { e.line("const uint32_t entered = ctx.target;"); e.line("ctx.target = 0;"); }          // a later call by name comes to the start
    if (e.jumps) e.line("const uint32_t back = uint32_t(ctx.lr) & ~3u;");
    if (jumps) e.line("uint32_t jump_to = 0;");
    if (jumps && entered) e.line("bool through_ctr = false, inside = false;");
    if (e.options.enter_hook) e.line("PPC_ENTER({});", e.place(e.fn.address));
    if (!entered) return;
    e.line("switch ({}) {{", e.switched("entered"));
    for (const uint32_t entry : e.fn.entries) e.line("case 0x{:X}: {}goto loc_{:X};", e.constant(entry), jumps ? "inside = true; " : "", entry);
    e.line("default: break;");
    e.line("}}");
}

void flat_jump(Emitter& e, const std::string& to, bool through_ctr) {
    e.jumps = true;
    e.line("jump_to = {} & ~3u;", to);
    if (!e.fn.entries.empty()) e.line("through_ctr = {};", through_ctr);
    e.line("goto dispatch;");
}

void flat_call(Emitter& e, const std::string& to) {
    e.calls_inside = true;
    e.line("if ({} - {} < 0x{:X}u) {{", to, e.place(e.fn.address), e.fn.size);
    e.line("jump_to = {};", to);
    if (!e.fn.entries.empty()) e.line("through_ctr = true;");
    e.line("goto dispatch_inside;");
    e.line("}}");
    e.line("PPC_CALL_INDIRECT_FUNC({});", to);
}

void flat_end(Emitter& e) {
    if (!e.jumps && !e.calls_inside) return;
    if (e.jumps) {
        // First of all, because the caller may be this very function, in another frame of the host.
        e.text += "dispatch:\n";
        e.line("if (jump_to == back) {{");
        leave(e);
        e.line("}}");
    }
    if (e.calls_inside) e.text += "dispatch_inside:\n";
    if (e.options.poll_loops) e.line("PPC_LOOP();");
    e.line("switch ({}) {{", e.switched("jump_to"));
    for (const uint32_t to : e.places) e.line("case 0x{:X}: goto loc_{:X};", e.constant(to), to);
    e.line("default: break;");
    e.line("}}");
    if (!e.fn.entries.empty()) {
        // Entered in the middle, by a jump: LR was not where this frame of the guest returns to, so a blr to somewhere else is taken for the return.
        e.line("if (inside && !through_ctr) {{");
        leave(e);
        e.line("}}");
    }
    e.line("{}", tail_call(e, "jump_to"));
}

}  // namespace nue::legacy::ppc::tool
