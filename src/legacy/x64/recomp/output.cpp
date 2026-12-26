// The files (output.h).
#include "output.h"

#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

namespace nue::x64recomp {

bool write_if_changed(const std::string& path, const std::string& content, std::string& error) {
    {
        std::ifstream old(path, std::ios::binary);
        if (old && std::string(std::istreambuf_iterator<char>(old), {}) == content) return true;
    }
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
    f.close();
    if (!f) { error = "cannot write " + path; return false; }
    return true;
}

bool write_code(const Program& program, std::vector<std::string>& problems, std::string& error) {
    const std::string& name = program.image.name;
    std::error_code failed;
    std::filesystem::create_directories(program.config.out_dir, failed);
    const std::string folder = program.config.out_dir + "/";
    const char* note = "// Written by nue_x64_recomp. Do not edit: run it again.\n";

    std::vector<const Function*> functions;
    for (const auto& [rva, f] : program.functions) if (f.host_symbol.empty()) functions.push_back(&f);
    std::vector<Output> texts(functions.size());
    std::atomic<size_t> next{0};
    const auto work = [&] { for (size_t i; (i = next.fetch_add(1)) < functions.size();) emit_function(program, *functions[i], texts[i]); };
    std::vector<std::thread> helpers;
    for (unsigned i = 1; i < std::min<size_t>(program.config.jobs, functions.size()); ++i) helpers.emplace_back(work);
    work();
    for (std::thread& t : helpers) t.join();
    for (const Output& o : texts) problems.insert(problems.end(), o.problems.begin(), o.problems.end());

    std::string header = std::string(note) + "#pragma once\n#include \"x64_context.h\"\n\nextern uint64_t " + name + "_image;                // where the image is; the loader writes it\n"
                       + "extern const X64Entry " + name + "_functions[];\nextern const uint32_t " + name + "_function_count;\nextern const X64Module " + name + "_module;\n\n";
    std::string table = std::string(note) + "#include \"" + name + ".h\"\n\nuint64_t " + name + "_image = 0;\nextern const X64Entry " + name + "_functions[] = {\n";
    for (const auto& [rva, f] : program.functions) {
        const std::string symbol = program.symbol(rva);
        header += "X64_EXTERN_FUNC(" + symbol + ");\n";
        char line[64];
        std::snprintf(line, sizeof line, "    {0x%" PRIx64 ", &", rva);
        table += line + symbol + "},\n";
    }
    if (program.functions.empty()) table += "    {0, nullptr},\n";
    table += "};\nextern const uint32_t " + name + "_function_count = " + std::to_string(program.functions.size()) + ";\n"
           + "extern const X64Module " + name + "_module = {" + name + "_functions, &" + name + "_function_count, &" + name + "_image, \"" + name + "\"};\n";
    if (!write_if_changed(folder + name + ".h", header, error) || !write_if_changed(folder + name + "_table.cpp", table, error)) return false;

    std::string list = name + "_table.cpp\n";
    unsigned files = 0;
    for (size_t i = 0; i < functions.size() || files == 0;) {
        std::string text = std::string(note) + "#include \"" + name + ".h\"\n";
        const uint64_t part = i < functions.size() ? functions[i]->rva / program.config.chunk_bytes : 0;
        for (; i < functions.size() && functions[i]->rva / program.config.chunk_bytes == part; ++i) { text += "\n"; text += texts[i].text; }
        char file[32];
        std::snprintf(file, sizeof file, "_%04u.cpp", files++);
        if (!write_if_changed(folder + name + file, text, error)) return false;
        list += name + file + "\n";
    }
    // files of an earlier run that had more of them would still be compiled by a build that takes what it finds
    for (unsigned i = files;; ++i) {
        char file[32];
        std::snprintf(file, sizeof file, "_%04u.cpp", i);
        if (!std::filesystem::remove(folder + name + file, failed)) break;
    }
    return write_if_changed(folder + name + "_files.txt", list, error);
}

}  // namespace nue::x64recomp
