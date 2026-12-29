// A function as C++:
//
//   SPU_FUNC(guest_00100) {
//       SPU_ENTER();
//       SPURegister r0, r3, r4;
//       if (ctx.pc != 0x100) [[unlikely]] {          what may be entered elsewhere, when a call has come back by way of run(), or after a stop
//           r3 = ctx.r[3];
//           switch (ctx.pc) {
//               case 0x118: goto at_00118;
//               default: SPU_ELSEWHERE();
//           }
//       }
//       r4 = ctx.r[4];
//       ...
#include "recomp/emitter.hpp"

namespace nue::legacy::cell_spu::tool {

void Emitter::mark_labels() {
    for (const uint32_t place : f_.entries) labels_.set(place / 4);
    for (size_t n = 0; n < f_.code.size(); ++n) {
        const uint32_t at = f_.code[n];
        each_way(u_, at, u_.insn(at), [&](uint32_t to) {
            if (u_.function_of(to) == &f_ && !(to == next(at) && n + 1 < f_.code.size() && f_.code[n + 1] == to && flow(u_, u_.insn(at), at) == Flow::Next)) labels_.set(to / 4);
        });
    }
    if (f_.code.front() != f_.start) labels_.set(f_.start / 4);
}

void Emitter::head() {
    line("SPU_ENTER();");
    if (u_.options.relocatable) line("const uint32_t base = ctx.base;");
    const Registers& all = use_.all();
    std::string names;
    for (size_t r = 0; r < all.size(); ++r) if (all[r]) names += fmt::format("{}r{}", names.empty() ? "" : ", ", r);
    if (!names.empty()) line("SPURegister {};", names);
    if (!f_.entries.empty()) {
        Registers needed;
        for (const uint32_t place : f_.entries) needed |= use_.live(use_.index(place));
        line("if (ctx.pc != {}) [[unlikely]] {{", place(f_.start));
        ++depth_;
        take(needed);
        line("switch ({}) {{", offset_from("ctx.pc"));
        ++depth_;
        for (const uint32_t place : f_.entries) line("case 0x{:X}: goto {};", u_.offset(place), label(place));
        line("default: SPU_ELSEWHERE();");
        --depth_;
        line("}}");
        --depth_;
        line("}}");
    }
    take(use_.live(use_.index(f_.start)));
    if (f_.code.front() != f_.start) line("goto {};", label(f_.start));
}

void Emitter::instruction(size_t n) {
    const uint32_t at = f_.code[n];
    const isa::Insn insn = u_.insn(at);
    if (labels_[at / 4]) fmt::format_to(std::back_inserter(out_), "{}:\n", label(at));
    if (u_.options.comments) line("// {:05X}  {}", at, isa::text(insn, at));
    const Flow f = flow(u_, insn, at);
    if (f == Flow::Next && (compute(insn) || memory(insn, at))) go_on(n);
    else control(n, insn, at, f);
}

std::string Emitter::text() {
    mark_labels();
    out_ = fmt::format("SPU_FUNC({}) {{\n", f_.name);
    head();
    for (size_t n = 0; n < f_.code.size(); ++n) instruction(n);
    out_ += "}\n";
    return std::move(out_);
}

std::string translate(const Unit& u, const Function& f) { return Emitter(u, f).text(); }

}  // namespace nue::legacy::cell_spu::tool
