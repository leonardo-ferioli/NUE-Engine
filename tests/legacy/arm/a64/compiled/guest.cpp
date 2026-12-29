// The compiled library as a Program for the recompiler.
//
//   make <library.so> <folder>
#include "a64/compiled/elf.hpp"

#include <cstdio>
#include <filesystem>

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    a64_compiled::Library library;
    std::string error;
    library.program.name = "subjects";
    if (a64_compiled::read_library(argv[1], library, &error) && save(library.program, std::filesystem::path(argv[2]) / "subjects", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
