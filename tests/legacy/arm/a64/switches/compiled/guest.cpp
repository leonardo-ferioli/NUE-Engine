#include "a64/switches/compiled/elf.hpp"
#include "compiled64_names.h"

#include <cstdio>

// COMPILED_NAMES, COMPILED_FOLDER: guest.cmake writes them
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    for (const char* const name : {COMPILED_NAMES}) {
        a64_test::Compiled c;
        if (!a64_test::read_elf(std::string(COMPILED_FOLDER "/") + name + ".elf", c, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
        c.program.name = name;
        if (std::string(name).find("_alone") != std::string::npos) c.program.eh_frame_header = nue::legacy::arm::kNowhere;            // only where `run` begins
        if (!save(c.program, folder / name, &error)) return std::fprintf(stderr, "ERROR: %s\n", error.c_str()), 1;
    }
    return 0;
}
