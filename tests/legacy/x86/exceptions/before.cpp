// Once, while this package goes in: functions without places to resume at give the same text as the translate() before it, over the guests of the other tests.
#include "nue_test.h"
#include "recomp/emitter.hpp"

using namespace nue::legacy::x86::tool;

namespace {
constexpr bool (*kFamilies[])(Emitter&) = {emit_atomic, emit_move, emit_arith, emit_logic, emit_control, emit_stack, emit_shift, emit_bits, emit_muldiv, emit_string, emit_flags, emit_system,
    emit_x87_move, emit_x87_arith, emit_x87_compare, emit_x87_control, emit_x87_function, emit_mmx, emit_sse_move, emit_sse_arith, emit_sse_compare, emit_sse_convert};

bool goes_on(const Flow& f) { return f.next && f.kind != Flow::Jump && f.kind != Flow::IndirectJump && f.kind != Flow::Return && f.kind != Flow::Stop; }

std::string before_this(Unit& unit, const Function& fn) {
    Emitter e(unit, fn);
    e.text = fmt::format("// {:08X}\nX86_FUNC({}) {{\n", fn.entry, fn.name);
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
    e.text += "}\n\n";
    return std::move(e.text);
}
}  // namespace

int main(int argc, char** argv) {
    for (int n = 1; n < argc; ++n) {
        Unit unit;
        std::string error;
        if (!read_options(std::string(argv[n]) + "/recomp.toml", unit.options, &error) || !open_program(unit, &error)) return std::printf("%s\n", error.c_str()), 1;
        find_functions(unit);
        size_t same = 0, bytes = 0;
        for (const auto& [address, f] : unit.functions) {
            const std::string now = translate(unit, f);
            CHECK(f.resume.empty() && f.start != Start::Resume);
            same += now == before_this(unit, f);
            bytes += now.size();
        }
        CHECK_EQ(same, unit.functions.size());
        std::printf("%s: %zu functions, %zu the same, %zu bytes\n", argv[n], unit.functions.size(), same, bytes);
    }
    return nue_test::failures() ? 1 : 0;
}
