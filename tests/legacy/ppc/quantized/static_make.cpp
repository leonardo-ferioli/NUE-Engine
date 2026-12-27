// Writes the guest of fixed.hpp under its two names. The recompiler's own analysis has to find out which GQRs nobody writes.
#include "quantized/fixed_guest.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    if (argc != 2) return 2;
    std::string error;
    for (const char* name : {"on", "off"})
        if (!save(test::fixed_program(name), std::filesystem::path(argv[1]) / name, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    return 0;
}
