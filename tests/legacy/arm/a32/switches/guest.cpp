#include "a32/switches/code.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    for (const switch_test::Isa isa : {switch_test::Isa::V4T, switch_test::Isa::V5TE}) {
        const nue::legacy::arm::Program p = switch_test::switches(isa).program;
        if (!save(p, folder / p.name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    }
    return 0;
}
