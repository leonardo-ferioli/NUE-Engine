// A program as text: control flow with the clauses below it, in the way AMD's tools and Mesa print it.
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "shaders/microcode/disassemble.hpp"

#include <cstdarg>
#include <cstdio>

namespace nue::legacy::wiiu::latte {
namespace microcode {

void append(std::string& to, const char* format, ...) {
    char line[256];
    va_list a;
    va_start(a, format);
    std::vsnprintf(line, sizeof line, format, a);
    va_end(a);
    to += line;
}

static std::string selection(const std::array<uint8_t, 4>& s) {
    std::string t;
    for (const uint8_t c : s) t += "xyzw01?_"[c & 7];
    return t;
}

static std::string exported(const Export& e) {
    std::string t = memory_name(e.op);
    const std::string burst = e.burst > 1 ? "-" + std::to_string(e.source + e.burst - 1u) : "";
    if (e.op == mem::EXPORT || e.op == mem::EXPORT_DONE) {
        static constexpr const char* kTypes[] = {"PIX", "POS", "PARAM", "?"};
        append(t, " %s%u", kTypes[e.type & 3], e.type == 1 ? e.base - 60u : unsigned(e.base));
        if (e.burst > 1) append(t, "-%u", (e.type == 1 ? e.base - 60u : unsigned(e.base)) + e.burst - 1);
        append(t, ", R%u%s%s.%s", e.source, burst.c_str(), e.source_relative ? "[AL]" : "", selection(e.select).c_str());
        return t;
    }
    static constexpr const char* kTypes[] = {"WRITE", "WRITE_IND", "READ", "READ_IND"};
    std::string mask;
    for (uint32_t c = 0; c < 4; ++c) mask += e.mask >> c & 1 ? "xyzw"[c] : '_';
    append(t, " %s(%u", kTypes[e.type & 3], e.base);
    if (e.type & 1) append(t, " + R%u.x * %u", e.index, e.element + 1u);
    append(t, "), R%u%s%s.%s ELEM_SIZE(%u) ARRAY_SIZE(%u)", e.source, burst.c_str(), e.source_relative ? "[AL]" : "", mask.c_str(), e.element + 1u, e.array_size + 1u);
    return t;
}

std::string text(const Cf& c) {
    std::string t;
    switch (c.kind) {
        case CfKind::Export: t = exported(c.exports); break;
        case CfKind::Fetch: t = cf_name(c.op); append(t, ": ADDR(%u) CNT(%u)", c.address, c.count); break;
        case CfKind::Alu:
            t = clause_name(c.op);
            append(t, ": ADDR(%u) CNT(%u)", c.address, c.count);
            for (uint32_t n = 0; n < 2; ++n) {
                const Kcache& k = c.alu.kcache[n];
                if (k.mode) append(t, " KCACHE%u(CB%u:%u-%u%s)", n, k.bank, k.line * 16u, k.line * 16u + (k.mode == 1 ? 15u : 31u), k.mode == 3 ? " + AL" : "");
            }
            if (c.alu.other_constants) t += " ALT_CONST";
            break;
        case CfKind::Flow:
            t = cf_name(c.op);
            switch (c.op) {
                case cf::JUMP: case cf::PUSH: case cf::PUSH_ELSE: case cf::ELSE: case cf::POP: case cf::POP_JUMP: case cf::POP_PUSH: case cf::POP_PUSH_ELSE:
                    if (c.pop) append(t, " POP_CNT(%u)", c.pop);
                    [[fallthrough]];
                case cf::CALL: case cf::LOOP_BREAK: case cf::LOOP_CONTINUE:
                    if (c.op != cf::POP) append(t, " ADDR(%u)", c.address);
                    break;
                case cf::LOOP_START: case cf::LOOP_START_NO_AL: append(t, " i%u", c.constant); [[fallthrough]];
                case cf::LOOP_START_DX10: case cf::LOOP_END: append(t, " ADDR(%u)", c.address); break;
                default: break;
            }
            if (c.condition == 1) t += " COND(NEVER)";
            else if (c.condition) append(t, " COND(%sb%u)", c.condition == 3 ? "!" : "", c.constant);
            break;
    }
    if (c.valid_pixels) t += " VPM";
    if (c.whole_quad) t += " WQM";
    if (!c.barrier) t += " NO_BARRIER";
    return t;
}

}  // namespace microcode

std::string disassemble(std::span<const uint32_t> code) {
    using namespace microcode;
    Program p;
    std::string error, out;
    const bool whole = decode(code, p, &error);
    uint32_t group = 0;
    for (const Cf& c : p.cf) {
        append(out, "%02u ", c.index);
        out += text(c) + "\n";
        for (const Group& g : c.alu.groups) {
            const std::string lines = text(g);
            size_t from = 0;
            for (bool first = true; from < lines.size(); first = false) {
                const size_t to = lines.find('\n', from);
                if (first) append(out, "   %4u  ", group); else out += "         ";
                out += lines.substr(from, to - from + 1);
                from = to + 1;
            }
            ++group;
        }
        for (const FetchInstruction& f : c.fetch) { append(out, "   %4u  ", group++); out += (f.is_memory ? text(f.memory) : f.is_vertex ? text(f.vertex) : text(f.texture)) + "\n"; }
        if (c.last) out += "END_OF_PROGRAM\n";
    }
    if (!whole) out += "; " + error + "\n";
    return out;
}

}  // namespace nue::legacy::wiiu::latte
