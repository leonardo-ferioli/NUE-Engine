// Descent from the known entries: every branch, call and fall-through, one function at a time. This first version takes a bx or a pop into pc as a return when it
// uses lr or the stack and as a jump otherwise, and knows only the jump tables that the options give: the package arm-a32-analyse (values along a straight line, tables, pointers in data).
#include "a32/analyse/function.hpp"

#include <deque>

namespace nue::legacy::arm::tool::a32 {
namespace {

struct Walker {
    Unit& unit;
    const Image& image;
    Analysis& out;
    std::deque<uint32_t> wanted;                        // keys of functions

    void want(uint32_t key) { if (!out.functions.count(key) && image.code(key & ~1u)) { out.functions[key].key = key; wanted.push_back(key); } }

    void site(CodeFunction& f, const Instr& i, Way way, uint32_t target = kUnknown) {
        Site s;
        s.way = way;
        s.target = target;
        s.back = i.end() | uint32_t(i.thumb);
        f.sites[i.pc] = s;
    }
    Way way_out(const CodeFunction& f, const Instr& i) const {
        if (i.op == Op::Ldm) return i.user ? Way::ExceptionReturn : Way::Return;
        if (i.data() && i.s) return Way::ExceptionReturn;
        if (i.loads()) return i.rn == 13 ? Way::Return : Way::Jump;
        if (i.rm == 14) return Way::Return;
        // pop {r3}; bx r3: how Thumb code of the ARMv4T returns to either state
        if (i.op == Op::Bx) if (const auto before = f.code.find(i.pc - 2); i.thumb && before != f.code.end() && before->second.op == Op::Ldm && before->second.rn == 13 && (before->second.list >> i.rm & 1)) return Way::Return;
        return Way::Jump;
    }
    void walk(CodeFunction& f) {
        const bool thumb = f.key & 1;
        std::deque<uint32_t> ahead{f.key & ~1u};
        while (!ahead.empty()) {
            uint32_t pc = ahead.front();
            ahead.pop_front();
            while (!f.code.count(pc)) {
                const Instr i = image.instruction(pc | uint32_t(thumb));
                f.code[pc] = i;
                if (i.op == Op::Undefined) { unit.problem("{}: no instruction at {:08X} ({:08X})", f.name, pc, i.raw); break; }
                if (i.target != kUnknown && (i.op == Op::Ldr || i.data())) out.constants.insert(i.target);
                const bool sometimes = i.cond != kAlways;
                if (i.op == Op::B) {
                    // A branch to another function's entry is a tail call; one inside this function's reach is part of it.
                    if (out.functions.count(i.target) && i.target != f.key) site(f, i, Way::Jump, i.target);
                    else ahead.push_back(i.target & ~1u);
                    if (!sometimes) break;
                } else if (i.op == Op::Bl || (i.op == Op::Blx && i.target != kUnknown)) {
                    want(i.target);
                    site(f, i, Way::Call, i.target);
                } else if (i.op == Op::Blx) {
                    site(f, i, Way::Call);
                } else if (const auto table = unit.options.switches.find(pc | uint32_t(thumb)); table != unit.options.switches.end()) {
                    site(f, i, Way::Switch);
                    for (const uint64_t t : table->second) { f.sites[pc].targets.push_back(uint32_t(t)); ahead.push_back(uint32_t(t) & ~1u); }
                    if (!sometimes) break;
                } else if (i.writes_pc()) {
                    // mov lr, pc before it: a call through a register of the ARMv4T
                    const auto before = f.code.find(pc - i.size);
                    if (before != f.code.end() && before->second.op == Op::Mov && before->second.rd == 14 && before->second.rm == 15) site(f, i, Way::Call);
                    else {
                        site(f, i, way_out(f, i));
                        if (!sometimes) break;
                    }
                }
                pc = i.end();
            }
        }
    }
};

}  // namespace

Analysis analyse(Unit& unit, const Image& image) {
    Analysis out;
    Walker w{unit, image, out, {}};
    std::map<uint32_t, std::string> names;
    if (unit.program.entry != kNowhere) w.want(uint32_t(unit.program.entry));
    for (const Function& f : unit.program.functions) { if (!f.name.empty()) names[uint32_t(f.address)] = f.name; if (!f.guess) w.want(uint32_t(f.address)); }
    for (const uint64_t e : unit.options.entries) w.want(uint32_t(e));
    while (!w.wanted.empty()) {
        const uint32_t key = w.wanted.front();
        w.wanted.pop_front();
        CodeFunction& f = out.functions[key];
        f.key = key;
        f.name = fmt::format("{}_{:08X}{}", unit.program.name, key & ~1u, key & 1 ? "t" : "");
        w.walk(f);
    }
    return out;
}

}  // namespace nue::legacy::arm::tool::a32
