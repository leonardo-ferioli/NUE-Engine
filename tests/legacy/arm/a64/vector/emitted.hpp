// What the emitter of Advanced SIMD writes for one word, with or without a row of the table of instructions: function.cpp asks only for words that have one.
#pragma once
#include "a64/emit/writer.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace vector_test {

struct Emitted {
    bool taken;                                                             // it is Advanced SIMD
    std::string text, problem;                                              // the lines behind each other; why it is refused
    bool translated() const { return taken && problem.empty() && !text.empty(); }
};
inline Emitted emitted(const nue::legacy::arm::tool::a64::Insn& i) {
    namespace tool = nue::legacy::arm::tool;
    struct Made {
        tool::Unit unit;
        Made() {
            unit.program.name = "p";
            unit.program.isa = nue::legacy::arm::Isa::A64;
            unit.program.relocatable = true;
            unit.program.segments = {{".text", 0, 0x2000, true, false, std::vector<uint8_t>(0x2000)}};
        }
    };
    static Made made;
    static const tool::a64::Image image(made.unit.program);
    static const tool::a64::Analysis analysis{};
    static const tool::a64::CodeFunction function{};
    made.unit.problems.clear();
    tool::a64::Writer w{made.unit, image, analysis, function, {}};
    Emitted e{tool::a64::emit_simd(w, i), "", ""};
    size_t at = 0;
    while (at < w.text.size()) {
        const size_t end = w.text.find('\n', at), begin = std::min(w.text.find_first_not_of(' ', at), end);
        e.text += (at ? " " : "") + w.text.substr(begin, end - begin);
        at = end + 1;
    }
    for (const std::string& problem : made.unit.problems) e.problem += problem;
    return e;
}
inline Emitted emitted(uint32_t word) { return emitted(nue::legacy::arm::tool::a64::decode(0x1000, word)); }

}  // namespace vector_test
