// Branches, calls and returns. What a `ret` or a `br` means was decided by the analysis (Way); here is the text for each.
#include "a64/emit/writer.hpp"

namespace nue::legacy::arm::tool::a64 {
namespace {

void call(Writer& w, const Insn& i) {
    const int64_t target = i.target();
    const std::string back = w.image_address(i.offset + 4);
    const CodeFunction* const f = w.analysis.find(target);
    uint64_t slot;
    if (w.function.after_word.count(i.offset)) {                                                  // the word behind is data: the callee reads it and comes back behind it
        if (f) w.line("A64_CALL_OVER_WORD({}, {});", f->name, back);
        else w.refuse(i, "a call over a data word to a place where no function begins");
    } else if (w.stub_slot(target, slot)) w.line("A64_CALL_INDIRECT(A64_LOAD64({}), {});", w.image_address(int64_t(slot)), back);
    else if (f) w.line("A64_CALL({}, {});", f->name, back);
    else {
        w.unit.note("{}: a call to {:X}, where no function begins", w.function.name, uint64_t(target));
        w.line("A64_CALL_INDIRECT({}, {});", w.image_address(target), back);
    }
    if (target >= 0 && w.unit.options.no_return.count(uint64_t(target))) w.line("A64_STOP(BadReturn, {}, c.x[30]);", back);       // function.cpp emits nothing behind it
    w.forget();
}

void through_register(Writer& w, const Insn& i) {
    const uint32_t n = i.bits(9, 5);
    const auto way = w.function.ways.find(i.offset);
    switch (way == w.function.ways.end() ? Way::Jump : way->second) {
        case Way::Return:
            if (n == 30) w.line("return;");
            else w.line("A64_RETURN_BY({});", w.x(n));
            break;
        case Way::ReturnOrGo:
            w.line("if ({} == link) A64_RETURN_BY(link);", w.x(n));
            w.jump(w.x(n));
            break;
        case Way::Go: case Way::Jump: w.jump(w.x(n)); break;
        case Way::Switch: {
            const auto s = w.function.switches.find(i.offset);
            if (s == w.function.switches.end() || s->second.empty()) w.unit.problem("{}: a jump table without targets at {:X}", w.function.name, i.offset);
            w.line("A64_SWITCH({}, {}) {{", w.x(n), w.unit.program.name);
            if (s != w.function.switches.end()) for (const uint32_t o : s->second) {
                w.line("case 0x{:X}:", o);
                w.go_to(o);
            }
            w.line("default: A64_SWITCH_MISS({});", w.image_address(i.offset));
            w.line("}}");
            break;
        }
    }
}

}  // namespace

bool emit_flow(Writer& w, const Insn& i) {
    const uint32_t t = i.bits(4, 0), bit = i.bits(31, 31) << 5 | i.bits(23, 19);
    const bool wide = i.bits(31, 31);
    const auto go = [&] {
        if (w.function.spins.count(i.offset)) w.line("A64_SPIN({});", w.image_address(i.offset));
        w.go_to(i.target());
    };
    const auto when = [&](const std::string& condition) {
        w.line("if ({}) {{", condition);
        go();
        w.line("}}");
    };
    switch (i.op()) {
        case A64Op::B_uncond: go(); return true;
        case A64Op::B_cond: when(w.condition(i.bits(3, 0))); return true;
        case A64Op::CBZ: when(w.r(wide, t) + " == 0"); return true;
        case A64Op::CBNZ: when(w.r(wide, t) + " != 0"); return true;
        case A64Op::TBZ: when(fmt::format("!({} >> {} & 1)", w.x(t), bit)); return true;
        case A64Op::TBNZ: when(fmt::format("{} >> {} & 1", w.x(t), bit)); return true;
        case A64Op::BL: call(w, i); return true;
        case A64Op::BLR:
            w.line("A64_CALL_INDIRECT({}, {});", w.x(i.bits(9, 5)), w.image_address(i.offset + 4));
            w.forget();
            return true;
        case A64Op::BR: case A64Op::RET: through_register(w, i); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
