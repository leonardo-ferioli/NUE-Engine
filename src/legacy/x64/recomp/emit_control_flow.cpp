// Emit: control (emitter.h). The guest's stack holds real return addresses: code reads them (unwinders, stack walks), and a function that switches stacks is found out
// by comparing.
#include "output.h"

namespace nue::x64recomp {

std::string Emit::label(uint64_t rva) const { return format("L_%llx", static_cast<unsigned long long>(rva)); }

void Emit::jump(uint64_t rva) {
    if (function.at(rva)) { line("goto %s;", label(rva).c_str()); return; }
    if (!program.function_at(rva)) { line("{ x64_call(c, %s); return; }", image(rva).c_str()); return; }       // nobody's code: stops there with the address
    const std::string callee = program.symbol(rva);
    if (function.resume.empty()) line("X64_TAIL(%s(c));", callee.c_str());
    else line("{ %s(c); return; }", callee.c_str());
}

void Emit::jump_if(const std::string& condition, uint64_t rva) {
    line("if (%s) {", condition.c_str());
    jump(rva);
    line("}");
}

void Emit::call(uint64_t rva) {
    line("x64_push64(c, %s);", image(in.next()).c_str());
    if (rva == in.next()) return;                      // call to the next instruction: only wants its address
    if (program.function_at(rva)) line("%s(c);", program.symbol(rva).c_str());
    else line("x64_call(c, %s);", image(rva).c_str());
}

void Emit::call_address(const std::string& target) {   // the target is worked out before the push: it may be read through rsp
    line("{ const uint64_t to = %s; x64_push64(c, %s); x64_call(c, to); }", target.c_str(), image(in.next()).c_str());
}

void Emit::tail_address(const std::string& target) {
    if (function.moves_stack) line("{ const uint64_t to = %s; if (c.r[4] != entry_rsp) x64_nonlocal(c, to); x64_call(c, to); return; }", target.c_str());
    else line("{ x64_call(c, %s); return; }", target.c_str());
}

void Emit::ret(unsigned extra_bytes) {
    if (function.moves_stack) line("if (c.r[4] != entry_rsp) { const uint64_t to = x64_pop64(c); c.r[4] += %u; x64_nonlocal(c, to); }", extra_bytes);
    line("{ c.r[4] += %u; return; }", 8 + extra_bytes);
}

void Emit::trap(const char* why) {
    std::string text;
    for (const char* p = why; *p; ++p) {
        if (*p == '"' || *p == '\\') text += '\\';
        text += *p;
    }
    line("x64_trap(c, %s, \"%s\");", image(in.rva).c_str(), text.c_str());
}

}  // namespace nue::x64recomp
