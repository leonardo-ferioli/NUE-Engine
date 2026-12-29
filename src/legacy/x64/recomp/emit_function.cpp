// The shape of one function (output.h): labels, one block of text per instruction, a goto where memory order is not the order it runs in, and, for a function that
// can be entered in the middle, the loop that catches X64Resume and goes there. With --fast the text then goes through locals.h, which wants it instruction by
// instruction.
#include "locals.h"
#include "output.h"

#include <algorithm>
#include <cstdio>

namespace nue::x64recomp {
namespace {

// The accesses of a function in Config::plain_memory, written from `begin` on: they ask for no order (x64_memory.h; on x86-64 there is no difference).
void give_up_order(std::string& text, size_t begin) {
    for (const char* access : {"X64_LOAD(", "X64_STORE("})
        for (size_t at = begin; (at = text.find(access, at)) != std::string::npos; at += 10) text.insert(at + 4, "STACK_");
}

struct Cut { const Step* step; uint64_t on; size_t label, text; };           // a Piece, by where it begins

}  // namespace

void emit_function(const Program& program, const Function& f, const CalleeChanges* changes, Output& out) {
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

    const size_t body = out.text.size();
    std::vector<Cut> cuts;
    if (f.steps.front().rva != f.rva) {
        cuts.push_back({nullptr, f.rva, body, body});
        out.line("goto L_" + hex(f.rva) + ";");
    }
    Decoded code;
    for (size_t i = 0; i < f.steps.size(); ++i) {
        const Step& s = f.steps[i];
        const size_t begin = out.text.size();
        if (std::binary_search(f.labels.begin(), f.labels.end(), s.rva)) out.text += "L_" + hex(s.rva) + ":;\n";
        const size_t text = out.text.size();
        cuts.push_back({&s, kNone, begin, text});
        if (!decode(program.image, s.rva, code)) { out.problems.push_back(program.image.name + "+" + hex(s.rva) + ": decoded once and not again"); continue; }
        if (program.config.comments) out.line("// " + hex(s.rva) + "  " + text_of(code));
        Emit e(program, f, s, code, out);
        if (!registry().emit(e)) e.problem("no translation for this instruction");
        if (f.plain_memory) give_up_order(out.text, text);
        if (s.falls_through() && (i + 1 == f.steps.size() || f.steps[i + 1].rva != s.next())) {
            cuts.push_back({nullptr, s.next(), out.text.size(), out.text.size()});
            e.jump(s.next());
        }
    }

    if (resumes) {
        out.line("} catch (const X64Resume& r) {");
        out.line("if (r.frame > entry_rsp) throw;                 // the frame of a function further out");
        out.line(lands ? "at = r.target ? r.target - " + image + " : 0;" : "at = r.target - " + image + ";");
        out.line("}");
    } else if (changes) {
        const std::string text = out.text.substr(body);
        const std::string_view all = text;
        std::vector<Piece> pieces;
        for (size_t i = 0; i < cuts.size(); ++i) {
            const Cut& c = cuts[i];
            const size_t end = i + 1 < cuts.size() ? cuts[i + 1].label : body + text.size();
            pieces.push_back({c.step, c.on, all.substr(c.label - body, c.text - c.label), all.substr(c.text - body, end - c.text)});
        }
        std::string fast, why;
        out.text.resize(body);
        if (in_locals(program, f, *changes, pieces, fast, why)) out.text += fast;
        else out.text += "    // its registers stay in the context: " + why + "\n" + text;
    }
    out.text += "}\n";
}

}  // namespace nue::x64recomp
