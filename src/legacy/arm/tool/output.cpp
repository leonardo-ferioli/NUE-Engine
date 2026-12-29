#include "tool/locals/locals.hpp"
#include "tool/parallel.hpp"
#include "tool/unit.hpp"

#include <algorithm>
#include <fstream>
#include <mutex>
#include <sstream>

namespace nue::legacy::arm::tool {
namespace {
bool write(const std::filesystem::path& path, const std::string& text, std::string* error) {
    {
        std::ifstream old(path, std::ios::binary);
        std::stringstream was;
        if (old && (was << old.rdbuf(), was.str() == text)) return true;                 // unchanged: the compiler has nothing to do
    }
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    if (!out && error) *error = "cannot write " + path.string();
    return bool(out);
}
// Which functions go into which file, in the order of their addresses.
std::vector<std::vector<const std::string*>> cut(const Unit& u) {
    std::vector<std::vector<const std::string*>> files;
    if (u.options.files == 0) {
        for (const auto& [key, text] : u.code) {
            if (files.empty() || files.back().size() >= u.options.functions_per_file) files.emplace_back();
            files.back().push_back(&text);
        }
        if (files.empty()) files.emplace_back();
        return files;
    }
    const uint64_t low = u.code.empty() ? 0 : u.code.begin()->first, high = u.code.empty() ? 0 : u.code.rbegin()->first;
    const uint64_t part = (high - low) / u.options.files + 1;
    files.resize(u.options.files);
    for (const auto& [key, text] : u.code) files[size_t((key - low) / part)].push_back(&text);
    return files;
}

// With files = 0 a program that shrinks needs fewer files. What is left of an earlier run would be compiled with the others: it goes, if this tool wrote it.
void remove_old(const Unit& u, size_t files, const std::string& head) {
    std::error_code code;
    const std::string before = u.program.name + ".", behind = ".cpp";
    std::vector<std::filesystem::path> old;
    for (const auto& entry : std::filesystem::directory_iterator(u.options.out, code)) {
        const std::string name = entry.path().filename().string();
        if (name.size() <= before.size() + behind.size() || !name.starts_with(before) || !name.ends_with(behind)) continue;
        const std::string number = name.substr(before.size(), name.size() - before.size() - behind.size());
        if (number.size() > 9 || number.find_first_not_of("0123456789") != std::string::npos || (number.size() > 1 && number[0] == '0') || std::stoul(number) < files) continue;
        std::ifstream in(entry.path(), std::ios::binary);
        std::string start(head.size(), '\0');
        if (in.read(start.data(), std::streamsize(start.size())) && start == head) old.push_back(entry.path());
    }
    for (const std::filesystem::path& p : old) std::filesystem::remove(p, code);
}

std::string bytes_of(const std::vector<uint8_t>& v) {
    std::string s;
    for (const uint8_t b : v) s += fmt::format("{}, ", b);
    return s;
}
}  // namespace

uint32_t crc32(const uint8_t* bytes, size_t count) {
    uint32_t crc = ~0u;
    for (size_t i = 0; i < count; ++i) {
        crc ^= bytes[i];
        for (int k = 0; k < 8; ++k) crc = crc & 1 ? crc >> 1 ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

size_t code_files(const Unit& unit) { return cut(unit).size(); }

bool write_files(const Unit& u, std::string* error) {
    std::error_code code;
    std::filesystem::create_directories(u.options.out, code);
    const bool wide = u.program.isa == Isa::A64;
    const std::string& name = u.program.name;
    const std::string head = "// Written by nue_arm_recomp.\n";

    std::string config = head + "#pragma once\n";
    if (wide) { if (u.options.check_returns) config += "#define A64_CHECK_RETURNS\n"; }
    else {
        const int arch = u.program.isa == Isa::V4T ? 4 : u.program.isa == Isa::V5TE ? 5 : u.program.isa == Isa::V6K ? 6 : 8;
        config += fmt::format("#define A32_ARCH {}\n#define A32_MODEL {}\n", arch, u.options.flat_memory ? "Flat" : "Pages");
    }

    // The header does not include code.h: the host's side only needs the module, and programs of different processors meet in one file there.
    const char* const context = wide ? "nue::legacy::arm::A64Context& c" : "nue::legacy::arm::A32Context& c, uint8_t* base";
    std::string header = head + fmt::format("#pragma once\n#include \"nue_legacy/arm/{}/module.hpp\"\n\n", wide ? "a64" : "a32");
    if (wide) header += fmt::format("extern uint64_t {}_image;\n", name);
    else if (u.program.relocatable) header += fmt::format("extern uint32_t {}_base;\n", name);
    for (const auto& [key, function] : u.names) header += fmt::format("void {}({});\n", function, context);
    header += fmt::format("extern const nue::legacy::arm::{} {}_module;\n", wide ? "A64Module" : "A32Module", name);

    std::string top = head + fmt::format("#include \"{}_config.h\"\n#include \"nue_legacy/arm/{}/code.h\"\n#include \"{}.h\"\nusing namespace nue::legacy::arm;\n\n", name, wide ? "a64" : "a32", name);
    const Options& o = u.options;
    if (o.locals.general || o.locals.vectors || o.registers_as_locals || o.vectors_as_locals) top += wide ? locals::a64_helpers : locals::a32_helpers;
    const std::vector<std::vector<const std::string*>> files = cut(u);

    std::vector<size_t> order(u.entries.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return u.entries[a].key < u.entries[b].key; });
    std::string module = head + fmt::format("#include \"{}.h\"\nusing namespace nue::legacy::arm;\n\n", name);
    module += fmt::format("static const {} kEntries[] = {{\n", wide ? "A64Entry" : "A32Entry");
    for (const size_t i : order) module += fmt::format("    {{0x{:X}, &{}}},\n", u.entries[i].key, u.entries[i].function);
    module += "    {0, nullptr}};\n";
    if (wide) {
        module += "static const A64ResumePoint kResumes[] = {\n";
        std::vector<Resume> resumes = u.resumes;
        std::sort(resumes.begin(), resumes.end(), [](const Resume& a, const Resume& b) { return a.offset < b.offset; });
        for (const Resume& r : resumes) module += fmt::format("    {{0x{:X}, 0x{:X}}},\n", r.offset, r.function);
        uint64_t image = 0;
        for (const Segment& s : u.program.segments) image = std::max(image, s.address + s.size);
        module += fmt::format("    {{0, 0}}}};\nstatic const uint8_t kId[] = {{{}0}};\nuint64_t {}_image;\n", bytes_of(u.program.id), name);
        module += fmt::format("const A64Module {0}_module = {{kA64CodeVersion, \"{0}\", 0x{1:X}ull, kId, {2}, 0x{3:X}, kEntries, {4}, kResumes, {5}, &{0}_image}};\n", name, code_hash(u.program),
            u.program.id.size(), image, u.entries.size(), resumes.size());
    } else {
        if (u.options.extents) {
            module += "static const A32Extent kExtents[] = {\n";
            for (const size_t i : order) module += fmt::format("    {{0x{:X}, 0x{:X}, 0x{:08X}}},\n", u.extents[i].address, u.extents[i].size, u.extents[i].crc);
            module += "    {0, 0, 0}};\n";
        }
        if (u.program.relocatable) module += fmt::format("uint32_t {}_base;\n", name);
        module += fmt::format("const A32Module {0}_module = {{kA32CodeVersion, \"{0}\", Isa({1}), {2}, {3}, 0x{4:X}ull, kEntries, {5}, {6}, {7}}};\n", name, uint32_t(u.program.isa), u.program.processor,
            u.program.overlay, code_hash(u.program), u.entries.size(), u.options.extents ? "kExtents" : "nullptr", u.program.relocatable ? "&" + name + "_base" : std::string("nullptr"));
    }

    bool ok = write(u.options.out / (name + "_config.h"), config, error) && write(u.options.out / (name + ".h"), header, error) && write(u.options.out / (name + ".module.cpp"), module, error);
    std::mutex lock;
    in_parallel(files.size(), [&](size_t i) {
        std::string text = top, what;
        for (const std::string* const function : files[i]) text.append(*function).append("\n");
        if (write(u.options.out / fmt::format("{}.{}.cpp", name, i), text, &what)) return;
        const std::lock_guard<std::mutex> guard(lock);
        if (ok && error) *error = what;
        ok = false;
    });
    if (ok) remove_old(u, files.size(), head);
    return ok;
}

}  // namespace nue::legacy::arm::tool
