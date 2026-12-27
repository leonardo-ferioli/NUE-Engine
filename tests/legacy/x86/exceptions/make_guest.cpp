#include "whole.hpp"

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    exceptions_test::Guest a;
    exceptions_test::write_guest(a);
    std::string error;
    if (!nue::legacy::x86::save(a.program(), std::string(argv[1]) + "/program", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    std::FILE* names = std::fopen((std::string(argv[1]) + "/labels.txt").c_str(), "w");
    if (!names) return 1;
    for (const auto& [name, address] : a.labels) std::fprintf(names, "%08X %s\n", unsigned(address), name.c_str());
    std::fclose(names);
    return 0;
}
