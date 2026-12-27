#include "a32/pointers/code.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    for (const pointers_test::Isa isa : {pointers_test::Isa::V4T, pointers_test::Isa::V5TE}) {
        const nue::legacy::arm::Program p = pointers_test::pointers(isa).program;
        if (!save(p, folder / p.name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    }
    return 0;
}
