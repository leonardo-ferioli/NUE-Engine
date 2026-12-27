#include "a32/switches/compiled/elf.hpp"
#include "compiled_names.h"

#include <cstdio>

// COMPILED_NAMES, COMPILED_FOLDER: guest.cmake writes them
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    for (const char* const name : {COMPILED_NAMES}) {
        compiled_test::Compiled c;
        if (!compiled_test::read_elf(std::string(COMPILED_FOLDER "/") + name + ".elf", c, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
        c.program.name = name;
        c.program.isa = std::string(name).find("v4t") != std::string::npos ? nue::legacy::arm::Isa::V4T : nue::legacy::arm::Isa::V5TE;
        if (!save(c.program, folder / name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    }
    return 0;
}
