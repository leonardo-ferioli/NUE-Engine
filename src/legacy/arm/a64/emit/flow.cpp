#include "a64/emit/writer.hpp"

namespace nue::legacy::arm::tool::a64 {

bool emit_flow(Writer& w, const Insn& i) {
    const uint32_t n = i.bits(9, 5), t = i.bits(4, 0);
    const bool wide = i.bits(31, 31);
    const auto when = [&](const std::string& condition) {
        w.line("if ({}) {{", condition);
        if (w.function.spins.count(i.offset)) w.line("A64_SPIN({});", w.image_address(i.offset));
        w.go_to(i.target());
        w.line("}}");
    };
    switch (i.op()) {
        case A64Op::B_uncond:
            if (w.function.spins.count(i.offset)) w.line("A64_SPIN({});", w.image_address(i.offset));
            w.go_to(i.target());
            return true;
        case A64Op::B_cond: when(w.condition(i.bits(3, 0))); return true;
        case A64Op::CBZ: when(w.r(wide, t) + " == 0"); return true;
        case A64Op::CBNZ: when(w.r(wide, t) + " != 0"); return true;
        case A64Op::TBZ: when(fmt::format("!({} >> {} & 1)", w.x(t), i.bits(31, 31) << 5 | i.bits(23, 19))); return true;
        case A64Op::TBNZ: when(fmt::format("{} >> {} & 1", w.x(t), i.bits(31, 31) << 5 | i.bits(23, 19))); return true;
        case A64Op::BL: {
            const std::string back = w.image_address(i.offset + 4);
            if (const CodeFunction* const f = w.analysis.find(i.target())) w.line("A64_CALL({}, {});", f->name, back);
            else w.line("A64_CALL_INDIRECT({}, {});", w.image_address(i.target()), back);
            return true;
        }
        case A64Op::BLR: w.line("A64_CALL_INDIRECT({}, {});", w.x(n), w.image_address(i.offset + 4)); return true;
        case A64Op::BR: case A64Op::RET: {
            const auto way = w.function.ways.find(i.offset);
            switch (way == w.function.ways.end() ? Way::Jump : way->second) {
                case Way::Return: w.line("return;"); break;
                case Way::Go: case Way::ReturnOrGo: case Way::Jump: w.line("A64_JUMP({});", w.x(n)); break;
                case Way::Switch:
                    w.line("const uint64_t to = {} - {}_image;", w.x(n), w.unit.program.name);
                    w.line("switch (to) {{");
                    if (const auto s = w.function.switches.find(i.offset); s != w.function.switches.end()) for (const uint32_t o : s->second) w.line("    case 0x{:X}: goto {};", o, w.label(o));
                    w.line("}}");
                    w.line("A64_STOP(SwitchMiss, {}, to);", w.image_address(i.offset));
                    break;
            }
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
