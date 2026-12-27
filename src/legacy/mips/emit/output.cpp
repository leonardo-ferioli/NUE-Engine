// Writes the folder of the output: <name>.h, <name>.0.cpp ..., <name>.module.cpp.
#include "emit/flow_writer.hpp"
#include "emit/out_files.hpp"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <system_error>

namespace nue::legacy::mips::recomp {

namespace { struct Close { void operator()(std::FILE* f) const { std::fclose(f); } }; }
using File = std::unique_ptr<std::FILE, Close>;

bool write_file(const std::filesystem::path& path, const std::string& text) {
    const std::string name = path.string();
    if (const File f{std::fopen(name.c_str(), "rb")}) {
        std::string old;
        char part[65536];
        while (const size_t n = std::fread(part, 1, sizeof part, f.get())) old.append(part, n);
        if (old == text) return true;
    }
    const File f{std::fopen(name.c_str(), "wb")};
    return f && std::fwrite(text.data(), 1, text.size(), f.get()) == text.size() && std::fflush(f.get()) == 0;
}

// The loads whose value arrives one instruction early (delay.cpp), after what write_analysis wrote: something to look at when a function goes wrong. As comments, so that the file can still be read back.
static bool note_early_loads(const std::string& path, std::vector<uint32_t> loads) {
    if (path.empty() || loads.empty()) return true;
    std::sort(loads.begin(), loads.end());
    loads.erase(std::unique(loads.begin(), loads.end()), loads.end());
    const File f{std::fopen(path.c_str(), "ab")};
    if (!f) return false;
    std::fprintf(f.get(), "\n# Loads in the delay slot of a jump whose target is not known, or reads the register at once. On the processor the instruction at the target still finds the old value; the output gives it the new one.\n# early_loads = [");
    for (size_t k = 0; k < loads.size(); ++k) std::fprintf(f.get(), "%s0x%08X", k == 0 ? "" : k % 12 ? ", " : ",\n#     ", loads[k]);
    return std::fprintf(f.get(), "]\n") > 0;
}

bool write_output(const Program& program, const Config& config, const Analysis& analysis, Problems& problems) {
    const Layout layout(program, config, analysis);

    // By address over the files, each with about the same amount of guest code.
    const unsigned files = config.files ? config.files : 1;
    std::vector<std::string> code(files);
    std::vector<uint32_t> early;
    uint64_t total = 0, before = 0;
    for (const GuestFunction& f : analysis.functions) total += f.size;
    for (size_t k = 0; k < analysis.functions.size(); ++k) {
        FunctionWriter writer(layout, k, problems);
        std::string& part = code[total ? size_t(std::min<uint64_t>(files - 1, before * files / total)) : 0];
        part += writer.write() + "\n";
        early.insert(early.end(), writer.early_loads().begin(), writer.early_loads().end());
        before += analysis.functions[k].size;
    }

    const std::filesystem::path folder(config.output);
    std::error_code ignored;                                            // a folder that cannot be made shows itself in the first file
    std::filesystem::create_directories(folder, ignored);
    bool ok = write_file(folder / (config.name + ".h"), header_text(layout)) && write_file(folder / (config.name + ".module.cpp"), module_text(layout));
    for (unsigned n = 0; n < files; ++n) ok = ok && write_file(folder / (config.name + "." + std::to_string(n) + ".cpp"), code_text(layout, code[n]));
    return ok && note_early_loads(config.analysis, std::move(early));
}

}  // namespace nue::legacy::mips::recomp
