// Everything that goes somewhere, as the analysis says it does (Site; passes/flow.cpp puts it together with what the instruction says itself). A place in this function is a
// goto, the start of another one a C++ call or a tail call, and what only the running guest knows goes through the table of functions.
#include "a32/emit/writer.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

// A value that goes to pc, as a key. bx, blx and from the ARMv5 on the loads take the state from bit 0; everything else stays in the state it is in.
std::string to_key(const Writer& w, const Instr& i, const std::string& value) {
    const bool exchanges = i.op == Op::Bx || i.op == Op::Blx || ((i.loads() || i.op == Op::Ldm) && w.unit.program.isa != Isa::V4T);
    if (exchanges) return fmt::format("a32_key({})", value);
    return i.thumb ? fmt::format("({}) | 1u", value) : fmt::format("({}) & ~3u", value);
}

// What the instruction writes into pc, after the statements that it takes to get there. The other registers that it changes are written.
std::string value_of(Writer& w, const Instr& i) {
    switch (i.op) {
        case Op::Bx: case Op::Blx: return w.reg(i, i.rm);
        case Op::BlSecond: case Op::BlxSecond: return fmt::format("c.r[14] + 0x{:X}u", i.imm);
        case Op::Ldm: emit_block(w, i); return "v15";
        case Op::Ldr:
            if (const std::string value = w.literal(i); !value.empty()) return value;
            if (!i.writeback) return fmt::format("A32_LDR({})", w.address(i));
            w.line("const uint32_t a = {};", i.pre ? w.address(i) : w.base_register(i));
            w.line("const uint32_t next = {};", i.pre ? "a" : w.address(i));
            w.line("const uint32_t loaded = A32_LDR(a);");
            w.line("c.r[{}] = next;", i.rn);
            return "loaded";
        default: return data_value(w, i);
    }
}
std::string key_of(Writer& w, const Instr& i) {
    const std::string value = value_of(w, i);
    if (i.op == Op::BlSecond) return fmt::format("({}) | 1u", value);
    if (i.op == Op::BlxSecond) return fmt::format("({}) & ~3u", value);
    return to_key(w, i, value);
}

// The guest is back from a call, but not at the instruction after it: the program had put another address into lr.
void go_on(Writer& w, const Instr& i, const Transfer& t) { if ((t.back & ~1u) != i.end()) emit_jump(w, i.pc, t.back); }

// `bx rN` and nothing else: how Thumb code of the ARMv4T calls through a register (__call_via_rN). -1: another function.
int through(const CodeFunction& f) {
    const auto first = f.code.find(f.key & ~1u);
    return first != f.code.end() && first->second.op == Op::Bx && first->second.cond == kAlways && first->second.rm < 14 ? first->second.rm : -1;
}
std::string subject(const Writer& w, const char* value) { return w.unit.program.relocatable ? fmt::format("{} - {}_base", value, w.unit.program.name) : value; }        // a case is a number
void cases(Writer& w, const Instr& i, const Transfer& t, const char* first) {
    for (const uint32_t key : std::set<uint32_t>(t.targets->begin(), t.targets->end())) {
        w.line("case 0x{:X}u:{}", key, first);
        emit_jump(w, i.pc, key);
    }
}

void call(Writer& w, const Instr& i, const Transfer& t) {
    const CodeFunction* const known = t.target == kUnknown ? nullptr : w.analysis.find(t.target);
    if (t.targets) {
        if (t.certain && known) w.line("A32_CALL_OPEN({}, {}, {});", known->name, w.place(t.target), w.place(t.back));
        else w.line("A32_CALL_KEY_OPEN({}, {});", t.certain ? w.place(t.target) : key_of(w, i), w.place(t.back));
        w.line("switch ({}) {{", subject(w, "A32_CAME_BACK_TO"));
        cases(w, i, t, " A32_CALL_DONE;");
        w.line("}}");
        w.line("A32_CALL_CLOSE({});", w.place(t.back));
        w.line("A32_JUMP({});", w.place(t.back));                                       // where the table lies: nobody has code there
        return;
    }
    if (t.certain) {
        if (const int n = known ? through(*known) : -1; n >= 0) {
            if (w.unit.options.safe_points == SafePoints::Blocks) {
                const Instr& bx = known->code.find(known->key & ~1u)->second;
                w.line("A32_SPEND({});", cost(bx, transfer(*known, bx, w.image), w.facts->costs, kStackRegion).always);
            }
            w.line("A32_CALL_KEY(a32_key(c.r[{}]), {});", n, w.place(t.back));
        } else if (known) w.line("A32_CALL({}, {}, {});", known->name, w.place(t.target), w.place(t.back));
        else w.line("A32_CALL_KEY({}, {});", w.place(t.target), w.place(t.back));
    } else if (known) {
        w.line("const uint32_t to = {};", key_of(w, i));
        w.line("if (to == {0}) A32_CALL({1}, {0}, {2});", w.place(t.target), known->name, w.place(t.back));
        w.line("else A32_CALL_KEY(to, {});", w.place(t.back));
    } else w.line("A32_CALL_KEY({}, {});", key_of(w, i), w.place(t.back));
    go_on(w, i, t);
}
void jump(Writer& w, const Instr& i, const Transfer& t) {
    if (t.certain) {
        if (t.links) w.line("c.r[14] = {};", w.place(t.back));
        emit_jump(w, i.pc, t.target);
        return;
    }
    const bool expected = t.target != kUnknown && reach(w.function, w.analysis, t.target) != Reach::Elsewhere;
    if (!expected && !t.links) { w.line("A32_JUMP({});", key_of(w, i)); return; }
    w.line("const uint32_t to = {};", key_of(w, i));
    if (t.links) w.line("c.r[14] = {};", w.place(t.back));
    if (expected) {
        w.line("if (to == {}) {{", w.place(t.target));
        emit_jump(w, i.pc, t.target);
        w.line("}}");
    }
    w.line("A32_JUMP(to);");
}
void switch_over(Writer& w, const Instr& i, const Transfer& t) {
    w.line("const uint32_t to = {};", key_of(w, i));
    w.line("switch ({}) {{", subject(w, "to"));
    cases(w, i, t, "");
    w.line("}}");
    w.line("A32_SWITCH_MISS(0x{:X}u, to);", i.pc);
}

}  // namespace

void emit_jump(Writer& w, uint32_t from, uint32_t key) {
    const Reach where = reach(w.function, w.analysis, key);
    // safe_points = "loops": time passes where the guest goes back. With `blocks` it has passed before this instruction.
    if (where != Reach::Elsewhere && (key & ~1u) <= from && w.unit.options.safe_points == SafePoints::Loops) w.line("A32_POLL(1, {});", w.place(key));
    switch (where) {
        case Reach::Here: w.line("goto {};", w.label(key & ~1u)); break;
        case Reach::Function: w.line("A32_TAIL_KEY({}, {});", w.analysis.find(key)->name, w.place(key)); break;
        case Reach::Elsewhere: w.line("A32_JUMP({});", w.place(key)); break;
    }
}

bool emit_branch(Writer& w, const Instr& i) {
    if (i.op == Op::BlFirst) { w.line("c.r[14] = {};", w.place(i.imm)); return true; }
    if (i.op == Op::Undefined || i.op == Op::Bkpt || i.op == Op::Rfe) return false;                 // function.cpp, system.cpp, media.cpp
    const Transfer t = transfer(w.function, i, w.image);
    switch (t.kind) {
        case Transfer::None: case Transfer::Stop: return false;
        case Transfer::Call: call(w, i, t); break;
        case Transfer::Jump: jump(w, i, t); break;
        case Transfer::Switch: switch_over(w, i, t); break;
        case Transfer::Return: { const std::string key = key_of(w, i); w.line("A32_RETURN({});", key); break; }
        case Transfer::ExceptionReturn: { const std::string to = i.data() ? data_return(w, i) : value_of(w, i); w.line("A32_EXCEPTION_RETURN({});", to); break; }
    }
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
