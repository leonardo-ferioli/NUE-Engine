// Instructions after which something else than the next line may run: branches, calls, channels, stops, asserts. The macros are those of nue_legacy/cell_spu/code.h.
//
// Before each place where control may leave, the registers that were written since the last one go back into the context. On a way that leaves only sometimes, they go back on that
// way, and the function's own way stays free of them.
#include "recomp/emitter.hpp"

namespace nue::legacy::cell_spu::tool {
using isa::Insn;
using isa::Op;
using isa::Shape;

std::string stores_of(const Registers& registers) {
    std::string s;
    for (size_t r = 0; r < registers.size(); ++r) if (registers[r]) s += fmt::format("{}ctx.r[{}] = r{};", s.empty() ? "" : " ", r, r);
    return s;
}
void Emitter::give_back(const Registers& registers) { if (registers.any()) line("{}", stores_of(registers)); }
void Emitter::take(const Registers& registers) {
    std::string s;
    for (size_t r = 0; r < registers.size(); ++r) if (registers[r]) s += fmt::format("{}r{} = ctx.r[{}];", s.empty() ? "" : " ", r, r);
    if (!s.empty()) line("{}", s);
}

void Emitter::go(const Way& way, const Registers& dirty) {
    switch (way.kind) {
        case Way::Here:
            if (way.looks) line("SPU_LOOP({}, {});", place(way.to), stores_of(dirty));
            line("goto {};", label(way.to));
            break;
        case Way::Other:
            give_back(dirty);
            line("SPU_TAIL({}, {});", u_.function_of(way.to)->name, place(way.to));
            break;
        case Way::Out:
            give_back(dirty);
            line("SPU_GO({});", place(way.to));
            break;
    }
}

void Emitter::go_on(size_t n) {
    const Way way = way_on(u_, f_, f_.code[n]);
    if (way.kind == Way::Here && n + 1 < f_.code.size() && f_.code[n + 1] == way.to) return;
    go(way, use_.dirty_after(n));
}

std::string Emitter::offset_from(const char* pc) const { return u_.options.relocatable ? fmt::format("{} - base", pc) : std::string(pc); }

std::string Emitter::call_of(const Function& target, uint32_t back) const {
    return fmt::format("SPU_CALL{}({}, {});", target.circle == f_.circle ? "_DEEP" : "", target.name, place(back));
}

namespace {
// The bits E and D of a branch to a register.
std::string interrupts(const Insn& n) {
    if (!n.enables() && !n.disables()) return {};
    return fmt::format("spu_allow_interrupts(ctx, {}, {});", n.enables(), n.disables());
}
bool lets_in(const Insn& n) { return n.enables() && !n.disables(); }
std::string target_of(const Insn& n) { return fmt::format("r{}.u32[3] & kCodeMask", n.ra); }
}  // namespace

// bi, and biz and its like when they branch. Where it is known to lead to in this program it goes there directly; for every other place run() knows what to do.
void Emitter::jump(size_t n, const Insn& insn, uint32_t at) {
    const Registers& dirty = use_.dirty(n);
    const std::string allow = interrupts(insn);
    const auto known = u_.targets.find(at);
    if (known == u_.targets.end()) {
        give_back(dirty);
        if (!allow.empty()) line("{}", allow);
        line("SPU_GO(r{}.u32[3]);", insn.ra);
        return;
    }
    line("{{");
    ++depth_;
    line("const uint32_t to = {};", target_of(insn));
    if (!allow.empty()) line("{}", allow);
    line("switch ({}) {{", offset_from("to"));
    ++depth_;
    for (const uint32_t to : known->second) {
        const Way way = way_to(u_, f_, at, to, lets_in(insn));
        if (way.kind == Way::Out) continue;
        line("case 0x{:X}:", u_.offset(to));
        ++depth_;
        go(way, dirty);
        --depth_;
    }
    line("default: break;");
    --depth_;
    line("}}");
    give_back(dirty);
    line("SPU_GO(to);");
    --depth_;
    line("}}");
}

void Emitter::call(size_t n, const Insn& insn, uint32_t at) {
    const uint32_t to = isa::target(insn, at), back = next(at);
    // An absolute address of a program that lies anywhere is no place of this one.
    const bool absolute = u_.options.relocatable && isa::info(insn.op).shape == Shape::BAL;
    const std::string there = absolute ? fmt::format("0x{:X}", to) : place(to);
    const Function* const target = leads_away(u_, insn, at) ? nullptr : u_.function_at(to);
    line("r{} = spu_link({});", insn.rt, place(back));
    give_back(use_.dirty(n) | writes(insn));
    if (!target) return line("SPU_GO({});", there);
    if (!u_.goes_on[at / 4]) return line("SPU_TAIL({}, {});", target->name, there);
    line("ctx.pc = {};", there);
    line("{}", call_of(*target, back));
    take(use_.live_after(n));
    go_on(n);
}

// bisl; bisled, which calls only when an event waits.
void Emitter::call_register(size_t n, const Insn& insn, uint32_t at, Flow flow) {
    const uint32_t back = next(at);
    const std::string allow = interrupts(insn);
    const bool event = flow == Flow::EventCall, on = event || u_.goes_on[at / 4];
    line("{{");
    ++depth_;
    line("const uint32_t to = {};", target_of(insn));       // before the link, which may go into the same register
    line("r{} = spu_link({});", insn.rt, place(back));
    if (event) {
        line("if (ctx.host->count(ctx, RdEventStat)) {{");
        ++depth_;
    }
    give_back(use_.dirty(n) | writes(insn));
    if (!allow.empty()) line("{}", allow);
    if (!on) line("SPU_GO(to);");
    else {
        line("ctx.pc = to;");
        std::vector<const Function*> known;
        if (const auto t = u_.targets.find(at); t != u_.targets.end()) for (const uint32_t to : t->second) if (const Function* const f = u_.function_at(to)) known.push_back(f);
        if (known.empty()) line("SPU_CALL_INDIRECT({});", place(back));
        else {
            line("switch ({}) {{", offset_from("to"));
            ++depth_;
            for (const Function* const f : known) line("case 0x{:X}: {} break;", u_.offset(f->start), call_of(*f, back));
            line("default: SPU_CALL_INDIRECT({}); break;", place(back));
            --depth_;
            line("}}");
        }
        take(use_.live_after(n));
    }
    if (event) {
        --depth_;
        line("}}");
    }
    --depth_;
    line("}}");
    if (on) go_on(n);
}

// Channels 13 to 15 are the processor's own, and spu_read_channel() and its like answer them.
void Emitter::ask_host(size_t n, const Insn& insn, uint32_t at) {
    const uint32_t back = next(at);
    give_back(use_.dirty(n));                               // all of them: whoever watches the program from the host sees it as it is
    if (insn.op == Op::rdch) {
        line("SPU_RDCH(ctx.r[{}], {}, {});", insn.rt, insn.ra, place(back));
        take(use_.live_after(n) & writes(insn));
    } else {
        line("SPU_WRCH({}, r{}.u32[3], {});", insn.ra, insn.rt, place(back));
    }
    go_on(n);
}

void Emitter::control(size_t n, const Insn& insn, uint32_t at, Flow flow) {
    const Registers& dirty = use_.dirty(n);
    switch (flow) {
        case Flow::Jump:
            if (leads_away(u_, insn, at)) {
                give_back(dirty);
                return line("SPU_GO({});", isa::info(insn.op).shape == Shape::BA ? fmt::format("0x{:X}", isa::target(insn, at)) : place(isa::target(insn, at)));
            }
            return go(way_to(u_, f_, at, isa::target(insn, at)), dirty);
        case Flow::Branch: {
            const uint32_t to = isa::target(insn, at);
            const Way way = leads_away(u_, insn, at) ? Way{Way::Out, to, false} : way_to(u_, f_, at, to);
            line("if ({}) {{", condition(insn));
            ++depth_;
            go(way, dirty);
            --depth_;
            line("}}");
            return go_on(n);
        }
        case Flow::Call: return call(n, insn, at);
        case Flow::ReadPlace:
            line("r{} = spu_link({});", insn.rt, place(next(at)));
            return go_on(n);
        case Flow::Stay:
            if (writes(insn).any()) line("r{} = spu_link({});", insn.rt, place(next(at)));
            give_back(dirty | writes(insn));
            return line("SPU_WAIT_FOR_GOOD({});", place(at));
        case Flow::Register: return jump(n, insn, at);
        case Flow::RegisterBranch:
            line("if ({}) {{", condition(insn));
            ++depth_;
            jump(n, insn, at);
            --depth_;
            line("}}");
            return go_on(n);
        case Flow::RegisterCall: case Flow::EventCall: return call_register(n, insn, at, flow);
        case Flow::Return: {
            give_back(dirty);
            if (const std::string allow = interrupts(insn); !allow.empty()) line("{}", allow);
            return line("SPU_GO(ctx.srr0);");
        }
        case Flow::Stop:
            give_back(dirty);
            return line("SPU_STOP(0x{:X}, {});", insn.op == Op::stopd ? 0x3FFFu : uint32_t(insn.imm), place(next(at)));
        case Flow::Illegal:
            give_back(dirty);
            return line("SPU_ILLEGAL({}, 0x{:08X}u);", place(at), insn.word);
        case Flow::Next: break;
    }
    if (asks_host(insn)) return ask_host(n, insn, at);
    switch (insn.op) {
        case Op::rchcnt: line("SPU_RCHCNT(r{}, {});", insn.rt, insn.ra); break;
        case Op::mfspr: line("r{} = SPURegister{{}};", insn.rt); break;             // the SPU has none of these registers: they read as 0
        case Op::dsync: line("SPU_DSYNC();"); break;
        case Op::sync:
            give_back(dirty);
            return line("SPU_SYNC({});", place(next(at)));
        case Op::heq: case Op::heqi: case Op::hgt: case Op::hgti: case Op::hlgt: case Op::hlgti:
            line("if ({}) [[unlikely]] {{", condition(insn));
            ++depth_;
            give_back(dirty);
            line("SPU_HALT({});", place(next(at)));
            --depth_;
            line("}}");
            break;
        default: break;                                                             // nop, lnop, hints, mtspr
    }
    go_on(n);
}

}  // namespace nue::legacy::cell_spu::tool
