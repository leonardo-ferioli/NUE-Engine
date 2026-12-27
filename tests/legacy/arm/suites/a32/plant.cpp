// plant <fault> <file> <file>: a generated file with an error in it (plant.hpp). It ends with an error when there was no place for one.
#include "suites/a32/plant.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

int main(int argc, char** argv) {
    if (argc != 4) return std::fprintf(stderr, "usage: plant <fault> <in> <out>\n"), 2;
    std::ifstream in(argv[2], std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const uint32_t fault = uint32_t(std::atoi(argv[1]));
    const size_t count = arm_suite::plant(text, fault);
    if (!count) return std::fprintf(stderr, "ERROR: nothing in %s to break (%s)\n", argv[2], arm_suite::fault_name(fault)), 1;
    std::ofstream out(argv[3], std::ios::binary);
    out << text;
    out.close();
    if (!out) return std::fprintf(stderr, "ERROR: cannot write %s\n", argv[3]), 1;
    std::printf("%s: %zu places\n", arm_suite::fault_name(fault), count);
    return 0;
}
