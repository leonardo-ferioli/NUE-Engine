// The files that a port compiles (translate.hpp).
#include "nue_legacy/ps2/vu_recomp/translate.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <set>
#include <tuple>

namespace nue::legacy::ps2::vu_recomp {

namespace {

constexpr const char* kFrom = "// Written by nue_ps2_vu_recomp (src/legacy/ps2/vu_recomp/README.md). Do not edit: it is written again.\n";
constexpr const char* kNames = "using namespace nue::legacy::ps2::vu_recomp;\nnamespace vu = nue::legacy::ps2::vu;\nusing nue::legacy::ps2::VectorUnit;\nusing nue::legacy::ps2::VuRegisters;\n";

std::string hexadecimal(uint64_t v) {
    char text[32];
    std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(v));
    return text;
}

std::string functions(const std::vector<const Translation*>& programs, size_t part, size_t parts) {
    std::string text;
    for (size_t n = part; n < programs.size(); n += parts) {
        const Translation& p = *programs[n];
        text += "\n// Unit " + std::to_string(p.unit) + ": " + std::to_string(p.pairs) + " instructions, " + std::to_string(p.nodes) + " with those that are here more than once, in " + std::to_string(p.blocks) + " blocks\n" + p.text;
    }
    return text;
}

}  // namespace

std::vector<OutputFile> output(const std::vector<Translation>& programs, const std::string& name, unsigned files) {
    // Two uploads of the same code are one program. The first one that fits is taken when it is started, so there is no use for a second
    std::vector<const Translation*> all;
    std::set<std::tuple<unsigned, uint32_t, uint32_t, uint32_t, uint64_t>> seen;
    for (const Translation& p : programs) if (!p.text.empty() && seen.insert({p.unit, p.start, p.begin, p.bytes, p.hash}).second) all.push_back(&p);
    // A program that jumps through a register may have been collected several times, with other code in the rest of the memory, and only once with the targets of its jumps. More than one translation fits then, and the unit
    // takes the first: the one that knows the most places
    std::stable_sort(all.begin(), all.end(), [](const Translation* a, const Translation* b) { return a->pairs > b->pairs; });
    const size_t parts = std::max(files, 1u);

    std::vector<OutputFile> out;
    out.push_back({name + ".h", std::string(kFrom) + "// The programs of the vector units that were translated: VectorUnit::add_natives(" + name + "_programs)\n#pragma once\n\n#include \"nue_legacy/ps2/vu/vu.hpp\"\n\nextern const std::span<const nue::legacy::ps2::VectorUnit::Native> " + name + "_programs;\n"});

    std::string table = std::string(kFrom) + "#include \"" + name + ".h\"\n#include \"nue_legacy/ps2/vu_recomp/code.hpp\"\n\n" + kNames;
    if (parts == 1) {
        table += functions(all, 0, 1);
    } else {
        table += "\n";
        for (const Translation* p : all) table += "uint32_t " + p->function + "(VectorUnit& unit);\n";
    }
    if (all.empty()) {
        table += "\nconst std::span<const VectorUnit::Native> " + name + "_programs = {};\n";
    } else {
        table += "\nstatic constexpr VectorUnit::Native kPrograms[] = {\n";
        for (const Translation* p : all) table += "    {" + hexadecimal(p->start) + ", " + hexadecimal(p->begin) + ", " + hexadecimal(p->bytes) + ", " + hexadecimal(p->hash) + "ull, " + p->function + "},\n";
        table += "};\nconst std::span<const VectorUnit::Native> " + name + "_programs = kPrograms;\n";
    }
    out.push_back({name + ".cpp", std::move(table)});
    if (parts > 1) for (size_t part = 0; part < parts; ++part) {
        std::string text = std::string(kFrom) + "#include \"nue_legacy/ps2/vu_recomp/code.hpp\"\n\n" + kNames;
        for (size_t n = part; n < all.size(); n += parts) text += "uint32_t " + all[n]->function + "(VectorUnit& unit);\n";
        out.push_back({name + "." + std::to_string(part) + ".cpp", text + functions(all, part, parts)});
    }
    return out;
}

bool write_files(const std::string& folder, const std::vector<OutputFile>& files, std::string& error) {
    namespace fs = std::filesystem;
    std::error_code ignored;
    fs::create_directories(folder, ignored);
    for (const OutputFile& file : files) {
        const std::string path = (fs::path(folder) / file.name).string();
        std::FILE* const f = std::fopen(path.c_str(), "wb");
        bool good = f != nullptr;
        if (f) {
            good = std::fwrite(file.text.data(), 1, file.text.size(), f) == file.text.size();
            good = std::fclose(f) == 0 && good;
        }
        if (!good) { error = "cannot write " + path; return false; }
    }
    return true;
}

}  // namespace nue::legacy::ps2::vu_recomp
