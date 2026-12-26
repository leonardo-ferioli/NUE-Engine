#include "a64/emit/writer.hpp"
#include "a64/passes/passes.hpp"

namespace nue::legacy::arm::tool::a64 {

std::string Writer::shifted(bool wide, uint32_t n, uint32_t type, uint32_t amount) const {
    const std::string v = r(wide, n);
    if (!amount) return v;
    switch (type) {
        case 0: return fmt::format("({} << {})", v, amount);
        case 1: return fmt::format("({} >> {})", v, amount);
        case 2: return wide ? fmt::format("uint64_t(int64_t({}) >> {})", v, amount) : fmt::format("uint32_t(int32_t({}) >> {})", v, amount);
        default: return fmt::format("a64_ror({}, {})", v, amount);
    }
}
std::string Writer::extended(uint32_t n, uint32_t option, uint32_t shift) const {
    static constexpr const char* kCast[] = {"uint64_t(uint8_t({}))", "uint64_t(uint16_t({}))", "uint64_t(uint32_t({}))", "{}", "uint64_t(int64_t(int8_t({})))", "uint64_t(int64_t(int16_t({})))",
                                            "uint64_t(int64_t(int32_t({})))", "{}"};
    const std::string v = fmt::format(fmt::runtime(kCast[option & 7]), x(n));
    return shift ? fmt::format("({} << {})", v, shift) : v;
}
std::string Writer::condition(uint32_t cond) const {
    static constexpr const char* kText[] = {"c.z", "!c.z", "c.c", "!c.c", "c.n", "!c.n", "c.o", "!c.o", "c.c && !c.z", "!c.c || c.z", "c.n == c.o", "c.n != c.o", "!c.z && c.n == c.o",
                                            "c.z || c.n != c.o", "true", "true"};
    return kText[cond & 15];
}
void Writer::go_to(int64_t target) {
    if (function.contains(target)) line("goto {};", label(uint32_t(target)));
    else if (const CodeFunction* const f = analysis.find(target)) line("A64_TAIL({});", f->name);
    else line("A64_JUMP({});", image_address(target));
}
void Writer::unimplemented(const Insn& i) {
    unit.problem("{}: not translated: {:X} {}", function.name, i.offset, format(i));
    line("A64_STOP(Unimplemented, {}, 0x{:X}u);", image_address(i.offset), i.word);
}

void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function) {
    Writer w{unit, image, analysis, function, {}};
    std::string text = fmt::format("A64_FUNC({}) {{\n", function.name);
    bool reached = true;
    for (uint32_t o = function.offset; o < function.offset + function.size; o += 4) {
        const bool label = function.labels.count(o);
        reached = reached || label;
        if (!reached) continue;                                                                  // words after a branch that nothing jumps to: data or padding
        const Insn i = image.instruction(o);
        w.text.clear();
        if (!i.valid()) {
            unit.problem("{}: no instruction at {:X} ({:08X})", function.name, o, i.word);
            w.line("A64_STOP(Undefined, {}, 0x{:X}u);", w.image_address(o), i.word);
        } else if (!emit_flow(w, i) && !emit_integer(w, i) && !emit_memory(w, i) && !emit_atomic(w, i) && !emit_system(w, i) && !emit_float(w, i) && !emit_simd(w, i)) w.unimplemented(i);
        if (label) text += w.label(o) + ": ;\n";
        text += unit.options.comments ? fmt::format("    {{  // {:X} {}\n", o, format(i)) : "    {\n";
        text += w.text + "    }\n";
        reached = !i.ends_flow();
    }
    if (reached) text += fmt::format("    A64_JUMP({});\n", w.image_address(int64_t(function.offset) + function.size));       // on into the next function
    text += "}\n";
    if (unit.options.registers_as_locals || unit.options.vectors_as_locals) registers_to_locals(function, unit.options.registers_as_locals, unit.options.vectors_as_locals, text);
    unit.code[function.offset] = text;
    unit.names[function.offset] = function.name;
    unit.entries.push_back({function.offset, function.name});
    for (const uint32_t r : function.resumes) unit.resumes.push_back({r, function.offset});
}

void translate(Unit& unit) {
    const Image image(unit.program);
    const Analysis analysis = analyse(unit, image);
    for (const auto& [offset, function] : analysis.functions) emit(unit, image, analysis, function);
}

}  // namespace nue::legacy::arm::tool::a64
