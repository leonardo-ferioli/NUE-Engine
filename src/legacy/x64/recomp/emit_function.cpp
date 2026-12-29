// The shape of one function (output.h): labels, one block of text per instruction, a goto where memory order is not the order it runs in, and, for a function that can
// be entered in the middle, the loop that catches X64Resume and goes there.
#include "output.h"

#include <algorithm>
#include <cstdio>

namespace nue::x64recomp {

void emit_function(const Program& program, const Function& f, Output& out) {
    const auto hex = [](uint64_t v) { char t[24]; std::snprintf(t, sizeof t, "%llx", static_cast<unsigned long long>(v)); return std::string(t); };
    const std::string image = program.image.name + "_image";
    out.text += "X64_FUNC(" + program.symbol(f.rva) + ") {\n";
    if (f.steps.empty()) {
        out.line("x64_trap(c, " + image + " + 0x" + hex(f.rva) + ", \"no code was found here\");");
        out.text += "}\n";
        return;
    }
    const bool resumes = !f.resume.empty(), lands = resumes && program.image.abi == Abi::Win64;
    if (resumes || f.moves_stack) out.line("const uint64_t entry_rsp = c.r[4];");
    if (resumes) {
        out.line("for (uint64_t at = ~uint64_t(0);;) try {");
        if (lands) out.line("if (at == 0) at = x64_land(c, entry_rsp) - " + image + ";              // a catch block runs in here, and says where to go on");
        out.line("switch (at) {");
        out.line("case ~uint64_t(0): break;");
        for (const uint64_t rva : f.resume) out.line("case 0x" + hex(rva) + ": goto L_" + hex(rva) + ";");
        out.line("default: x64_trap(c, " + image + " + at, \"execution cannot go on here: not a place this function can be entered at\");");
        out.line("}");
    }
    if (f.steps.front().rva != f.rva) out.line("goto L_" + hex(f.rva) + ";");

    Decoded code;
    for (size_t i = 0; i < f.steps.size(); ++i) {
        const Step& s = f.steps[i];
        if (std::binary_search(f.labels.begin(), f.labels.end(), s.rva)) out.text += "L_" + hex(s.rva) + ":;\n";
        if (!decode(program.image, s.rva, code)) { out.problems.push_back(program.image.name + "+" + hex(s.rva) + ": decoded once and not again"); continue; }
        if (program.config.comments) out.line("// " + hex(s.rva) + "  " + text_of(code));
        Emit e(program, f, s, code, out);
        if (!registry().emit(e)) e.problem("no translation for this instruction");
        if (s.falls_through() && (i + 1 == f.steps.size() || f.steps[i + 1].rva != s.next())) e.jump(s.next());
    }

    if (resumes) {
        out.line("} catch (const X64Resume& r) {");
        out.line("if (r.frame > entry_rsp) throw;                 // the frame of a function further out");
        out.line(lands ? "at = r.target ? r.target - " + image + " : 0;" : "at = r.target - " + image + ";");
        out.line("}");
    }
    out.text += "}\n";
}

}  // namespace nue::x64recomp
