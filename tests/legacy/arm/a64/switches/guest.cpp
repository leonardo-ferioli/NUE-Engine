#include "a64/switches/forms.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    a64_test::Forms g;
    std::string error;
    if (save(g.made(), std::filesystem::path(argv[1]) / "guest", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
