#include "recomp/emitter.hpp"

#include <algorithm>

namespace nue::legacy::x86::tool {
namespace {
constexpr bool (*kFamilies[])(Emitter&) = {emit_atomic, emit_move, emit_arith, emit_logic, emit_control, emit_stack, emit_shift, emit_bits, emit_muldiv, emit_string, emit_flags, emit_system,
    emit_x87_move, emit_x87_arith, emit_x87_compare, emit_x87_control, emit_x87_function, emit_mmx, emit_sse_move, emit_sse_arith, emit_sse_compare, emit_sse_convert};

bool goes_on(const Flow& f) { return f.next && f.kind != Flow::Jump && f.kind != Flow::IndirectJump && f.kind != Flow::Return && f.kind != Flow::Stop; }

// ---- functions with places to resume at (resume.hpp). The others get nothing of this
bool calls_setjmp(const Emitter& e, const Insn& i) { return e.fn.resume.contains(i.end()) && e.unit.decoder->flow(i).kind == Flow::Call; }

// The function of a place needs no `try`: the x86_resume that runs it has one. It only asks for whom it notes its own calls of setjmp.
void open_frame(Emitter& e) {
    const Function& fn = e.fn;
    if (fn.resume.empty()) return;
    if (fn.start == Start::Resume) {
        e.line("const X86Activation* const owner = x86_resumed(ctx, 0x{:X}u);", fn.entry);
        e.line("if (!owner) return x86_enter_place(ctx, base, 0x{:X}u);", fn.entry);
        e.line("const X86Activation& self = *owner;");
        return;
    }
    if (fn.funclet) {
        std::string places;
        for (const uint32_t p : fn.resume) places += fmt::format("0x{:X}u, ", p);
        e.line("static constexpr uint32_t places[] = {{{}0}};", places);
        e.line("const X86Activation self{{ctx.esp.u32, ctx.ebp.u32, places}};");
    } else e.line("const X86Activation self{{ctx.esp.u32}};");
    if (std::any_of(fn.code.begin(), fn.code.end(), [&](uint32_t address) { return calls_setjmp(e, e.unit.decoder->at(address)); })) e.line("const X86SetjmpScope setjmps{{ctx, self}};");
    e.line("X86Resume resume;");
    e.line("try {{");
}
void close_frame(Emitter& e) {
    if (e.fn.resume.empty() || e.fn.start == Start::Resume) return;
    std::string other;
    for (const uint32_t p : e.fn.resume) other += fmt::format("{}e.target != 0x{:X}u", other.empty() ? "" : " && ", p);
    e.line("return;");
    e.line("}} catch (const X86Resume& e) {{");
    e.line("    if (({}) || !self.owns(e)) throw;", other);
    e.line("    resume = e;");
    e.line("}}");
    e.line("x86_resume(ctx, base, resume, self);");
}
}  // namespace

std::string translate(Unit& unit, const Function& fn) {
    Emitter e(unit, fn);
    e.text = fmt::format("// {:08X}\nX86_FUNC({}) {{\n", fn.entry, fn.name);
    open_frame(e);
    e.line("X86Flags f;");
    e.line("x86_load_flags(ctx, f);");
    if (!fn.code.empty() && fn.code.front() != fn.entry) e.line("goto loc_{:08X};", fn.entry);
    for (size_t n = 0; n < fn.code.size(); ++n) {
        const uint32_t address = fn.code[n];
        e.i = unit.decoder->at(address);
        if (fn.labels.contains(address)) e.text += fmt::format("loc_{:08X}:\n", address);
        if (unit.options.comments) e.line("// {:08X}  {}", address, unit.decoder->text(e.i));
        if (!e.i.valid) {
            e.problem("no instruction, reached from {}", fn.name);
            e.line("X86_TRAP(0x{:X}u, \"no instruction\");", address);
            continue;
        }
        if (calls_setjmp(e, e.i)) e.line("x86_note_setjmp(ctx, 0x{:X}u, ctx.esp.u32, self);", e.i.end());
        const size_t before = e.text.size();
        bool done = false;
        for (const auto family : kFamilies) if ((done = family(e))) break;
        if (!done) {
            e.text.resize(before);
            e.problem("not translated: {}", unit.decoder->text(e.i));
            e.line("X86_TRAP(0x{:X}u, \"not translated: {}\");", address, unit.decoder->text(e.i));
        }
        const std::string statement = e.text.substr(before);
        e.text.resize(before);
        e.text += "    {\n" + statement + "    }\n";
        const Flow flow = unit.flow(e.i);
        if (goes_on(flow)) {
            if (n + 1 == fn.code.size() || fn.code[n + 1] != flow.next) e.line("{{ {} }}", e.go(flow.next));
        } else if (flow.kind == Flow::Call || flow.kind == Flow::IndirectCall) e.line("X86_TRAP(0x{:X}u, \"a call returned that does not return\");", address);
    }
    close_frame(e);
    e.text += "}\n\n";
    return std::move(e.text);
}

}  // namespace nue::legacy::x86::tool
