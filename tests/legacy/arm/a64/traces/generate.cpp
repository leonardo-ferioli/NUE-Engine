// generate <traces.bin> <folder> <files> [<fault>]: one C++ function for each word of the recordings, by the recompiler's own decoder and emitter. With a fault
// (suites/a64/plant.hpp) only the forms are there in which it changed something.
//
// It writes code.<n>.cpp, and table.cpp with a pointer for each word, null where there is no function.
#include "a64/emit/writer.hpp"
#include "a64/traces/traces.hpp"
#include "suites/a64/plant.hpp"
#include "tool/unit.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;

namespace {

// What the emitter writes for a word that stands alone: function.cpp would put it between labels, and a way out behind it.
class Emitter {
public:
    Emitter() : image_((prepare(unit_), unit_.program)) {}
    // Empty when it is refused; `why` says why.
    std::string lines(uint32_t word, std::string& why) {
        const a64::Insn i = a64::decode(0x1000, word);
        unit_.problems.clear();
        if (!i.valid()) return why = "the decoder has no row for it", "";
        a64::Writer w{unit_, image_, analysis_, function_, {}};
        if (!a64::emit_float(w, i) && !a64::emit_simd(w, i)) return why = "no emitter takes it", "";
        why.clear();
        for (const std::string& p : unit_.problems) why += p;
        return why.empty() ? w.text : "";
    }
private:
    static void prepare(Unit& unit) {
        unit.program.name = "traces";
        unit.program.isa = Isa::A64;
        unit.program.relocatable = true;
        unit.program.segments = {{".text", 0, 0x2000, true, false, std::vector<uint8_t>(0x2000)}};
    }
    Unit unit_;
    const a64::Image image_;
    const a64::Analysis analysis_{};
    const a64::CodeFunction function_{};
};

bool write(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    if (!out) std::fprintf(stderr, "ERROR: cannot write %s\n", path.c_str());
    return bool(out);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4 && argc != 5) return std::fprintf(stderr, "usage: generate <traces.bin> <folder> <files> [<fault>]\n"), 2;
    traces::Traces t;
    if (!traces::read(argv[1], t)) return 1;
    const std::string folder = argv[2];
    const size_t files = size_t(std::atoi(argv[3]));
    const uint32_t fault = argc == 5 ? uint32_t(std::atoi(argv[4])) : 0;
    if (!files) return 2;

    Emitter emitter;
    std::vector<std::string> bodies(t.words.size());
    size_t refused = 0, written = 0, forms = 0;
    for (const traces::Form& f : t.forms) {
        size_t planted = 0;
        for (uint32_t k = 0; k < f.words; ++k) {
            std::string why, &body = bodies[f.words_at + k];
            body = emitter.lines(t.words[f.words_at + k], why);
            if (!why.empty()) std::fprintf(stderr, "ERROR: %s, word %u (%08x): %s\n", f.name, k, t.words[f.words_at + k], why.c_str()), ++refused;
            if (fault) planted += a64_suite::plant(body, fault);
        }
        if (fault && !planted) for (uint32_t k = 0; k < f.words; ++k) bodies[f.words_at + k].clear();
        else ++forms;
    }
    if (refused) return std::fprintf(stderr, "ERROR: %zu of %zu words are refused\n", refused, t.words.size()), 1;

    std::vector<std::string> text(files, "#include \"nue_legacy/arm/a64/code.h\"\nusing namespace nue::legacy::arm;\n\n");
    std::string declarations = "#include \"nue_legacy/arm/a64/context.h\"\n#include <cstddef>\nusing namespace nue::legacy::arm;\n\n";
    std::string table = "\nextern const A64Function kFunctions[];\nextern const size_t kFunctionCount;\nconst A64Function kFunctions[] = {\n";
    for (size_t n = 0; n < bodies.size(); ++n) {
        if (bodies[n].empty()) { table += "    nullptr,\n"; continue; }
        const std::string name = fmt::format("word_{:05}", n), declaration = fmt::format("void {}(A64Context& c);\n", name);
        // Declared before it is defined, as the recompiler's own files do: A64_FUNC says __restrict, which would be part of its name on Windows.
        text[n * files / bodies.size()] += fmt::format("{}A64_FUNC({}) {{  // {:08X}\n{}}}\n\n", declaration, name, t.words[n], bodies[n]);
        declarations += declaration;
        table += fmt::format("    &{},\n", name);
        ++written;
    }
    table += fmt::format("}};\nconst size_t kFunctionCount = {};\n", bodies.size());
    for (size_t n = 0; n < files; ++n) if (!write(fmt::format("{}/code.{}.cpp", folder, n), text[n])) return 1;
    if (!write(folder + "/table.cpp", declarations + table)) return 1;
    std::printf("%zu functions for %zu forms (%s)\n", written, forms, a64_suite::fault_name(fault));
    return written ? 0 : 1;
}
