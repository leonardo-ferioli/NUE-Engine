#include "a32/overlay/code.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    std::string error;
    for (const overlay_test::Program& p : {overlay_test::resident(), overlay_test::large(false), overlay_test::large(true), overlay_test::part()})
        if (!save(p, folder / p.name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    return 0;
}
