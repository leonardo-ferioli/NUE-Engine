#include "a32/returns/code.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    for (const returns_test::Isa isa : {returns_test::Isa::V4T, returns_test::Isa::V5TE}) {
        const returns_test::Returns r = returns_test::returns(isa);
        if (!save(r.program, folder / r.program.name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    }
    return 0;
}
