// Writes the cases of a family (cases.hpp): cases.bin, one function per instruction, aligned to 16 bytes and ended by ret; cases.toml for the recompiler; cases.inc for
// run_cases.cpp.
#include "cases.hpp"
#include "analyse/program.h"

using namespace nue::x64test;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    Cases cases;
    add_cases(cases);
    if (cases.refused || cases.all.empty()) { std::printf("%u forms do not exist, %zu cases\n", cases.refused, cases.all.size()); return 1; }

    const std::string out = std::string(argv[1]) + "/";
    nue::x64recomp::Image image;
    std::string toml = "raw = true\nflags_dead_at_calls = false\nfunctions = [", list;                  // run_cases.cpp compares the flags after the return
    for (const Case& c : cases.all) {
        while (image.memory.size() % 16) image.memory.push_back(0xCC);
        image.memory.insert(image.memory.end(), c.code.begin(), c.code.end());
        image.memory.push_back(0xC3);
    }
    image.sections.assign(1, {"cases", 0, image.memory.size(), true, false, true});
    uint64_t rva = 0;
    for (const Case& c : cases.all) {
        rva = (rva + 15) & ~uint64_t(15);
        nue::x64recomp::Decoded d;
        if (!nue::x64recomp::decode(image, rva, d) || d.info.length != c.code.size()) { std::printf("case at %llx is not one instruction\n", static_cast<unsigned long long>(rva)); return 1; }
        const uint32_t ignored = c.options.ignored_flags != ~0u ? c.options.ignored_flags : d.info.cpu_flags ? d.info.cpu_flags->undefined : 0;
        char text[512];
        std::snprintf(text, sizeof text, "0x%llx, ", static_cast<unsigned long long>(rva));
        toml += text;
        std::string bytes;
        for (const uint8_t b : c.code) { std::snprintf(text, sizeof text, "0x%02x,", b); bytes += text; }
        std::snprintf(text, sizeof text, "{0x%llx, \"%s\", {%s}, %zu, 0x%x, \"%s\", %s, %s, %u},\n", static_cast<unsigned long long>(rva), nue::x64recomp::text_of(d).c_str(), bytes.c_str(), c.code.size(),
                      ignored, ZydisISASetGetString(d.info.meta.isa_set), c.options.estimate ? "true" : "false",
                      d.info.meta.category == ZYDIS_CATEGORY_STRINGOP ? "true" : "false", c.options.float_bytes);
        list += text;
        rva += c.code.size() + 1;
    }
    toml += "]\n";
    const auto write = [&](const char* name, const void* data, size_t size) {
        std::FILE* f = std::fopen((out + name).c_str(), "wb");
        return f && std::fwrite(data, 1, size, f) == size && std::fclose(f) == 0;
    };
    if (!write("cases.bin", image.memory.data(), image.memory.size()) || !write("cases.toml", toml.data(), toml.size()) || !write("cases.inc", list.data(), list.size())) return 1;
    std::printf("%zu cases\n", cases.all.size());
    return 0;
}
