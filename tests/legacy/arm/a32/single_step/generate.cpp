// generate <cases.bin> <folder> <files> [<fault>]: one C++ function for each recorded case, by the recompiler's own decoder and emitter. There is no analysis: the function is
// the one instruction at its own address, and where it goes is the test's business. With a fault (suites/a32/plant.hpp) only the functions are there that it changed.
//
// It writes code.<n>.cpp, and table.cpp with a pointer for each case, null where there is no function.
#include "a32/emit/writer.hpp"
#include "a32/single_step/cases.hpp"
#include "suites/a32/plant.hpp"
#include "tool/unit.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;

static std::string translated(const single_step::Case& c, const std::string& name) {
    const bool thumb = arm_suite::thumb(c.before);
    Unit unit;
    unit.options.safe_points = SafePoints::None;
    unit.options.landings = Landings::None;
    unit.program.name = "single_step";
    unit.program.isa = Isa::V4T;
    Segment s;
    s.name = "instruction";
    s.address = c.address;
    s.size = thumb ? 2 : 4;
    s.execute = s.write = true;                                                 // written to: so a load relative to pc stays a load
    for (uint32_t n = 0; n < s.size; ++n) s.bytes.push_back(uint8_t(c.word >> (8 * n)));
    unit.program.segments.push_back(std::move(s));

    a32::CodeFunction f;
    f.key = c.address | uint32_t(thumb);
    f.name = name;
    f.code[c.address] = thumb ? a32::decode_thumb(c.address, uint16_t(c.word), 0, Isa::V4T) : a32::decode_arm(c.address, c.word, Isa::V4T);
    const a32::Image image(unit.program);
    const a32::Analysis analysis{};
    a32::emit(unit, image, analysis, f);
    for (const std::string& p : unit.problems) std::fprintf(stderr, "%s\n", p.c_str());
    return unit.problems.empty() ? unit.code[f.key] : std::string();
}

static bool write(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    if (!out) std::fprintf(stderr, "ERROR: cannot write %s\n", path.c_str());
    return bool(out);
}

int main(int argc, char** argv) {
    if (argc != 4 && argc != 5) return std::fprintf(stderr, "usage: generate <cases.bin> <folder> <files> [<fault>]\n"), 2;
    single_step::Cases cases;
    if (!single_step::read(argv[1], cases)) return 1;
    const std::string folder = argv[2];
    const size_t files = size_t(std::atoi(argv[3]));
    const uint32_t fault = argc == 5 ? uint32_t(std::atoi(argv[4])) : 0;

    std::vector<std::string> text(files, "#define A32_ARCH 4\n#define A32_MODEL Pages\n#include \"nue_legacy/arm/a32/code.h\"\nusing namespace nue::legacy::arm;\n\n");
    std::string declarations = "#include \"nue_legacy/arm/a32/context.h\"\n#include <cstddef>\nusing namespace nue::legacy::arm;\n\n";
    std::string table = "\nextern const A32Function kFunctions[];\nextern const size_t kFunctionCount;\nconst A32Function kFunctions[] = {\n";
    size_t written = 0;
    for (size_t n = 0; n < cases.all.size(); ++n) {
        const std::string name = fmt::format("case_{:04}", n);
        std::string code;
        if (!single_step::aside(cases.all[n])) {
            code = translated(cases.all[n], name);
            if (code.empty()) return std::fprintf(stderr, "ERROR: no code for case %zu\n", n), 1;
            if (fault && !arm_suite::plant(code, fault)) code.clear();
        }
        table += code.empty() ? "    nullptr,\n" : fmt::format("    &{},\n", name);
        if (code.empty()) continue;
        // Declared before it is defined, as the recompiler's own files do: A32_FUNC says __restrict, which would be part of its name on Windows.
        const std::string declaration = fmt::format("void {}(A32Context& c, uint8_t* base);\n", name);
        text[n * files / cases.all.size()] += declaration + code + "\n";
        declarations += declaration;
        ++written;
    }
    table += fmt::format("}};\nconst size_t kFunctionCount = {};\n", cases.all.size());
    for (size_t n = 0; n < files; ++n) if (!write(fmt::format("{}/code.{}.cpp", folder, n), text[n])) return 1;
    if (!write(folder + "/table.cpp", declarations + table)) return 1;
    std::printf("%zu functions of %zu cases (%s)\n", written, cases.all.size(), arm_suite::fault_name(fault));
    return written ? 0 : 1;
}
