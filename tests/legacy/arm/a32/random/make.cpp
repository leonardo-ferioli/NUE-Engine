// make <folder>: the two guests (program.hpp) as program folders for the recompiler, random4 for the ARMv4T and random5 for the ARMv5TE.
#include "a32/random/program.hpp"

#include <cstdio>
#include <exception>
#include <filesystem>

using namespace nue::legacy::arm;

static bool write(const std::filesystem::path& folder, Isa isa, const char* name) {
    random_guest::Guest guest = random_guest::make(isa);
    Program p;
    p.name = name;
    p.isa = isa;
    for (const random_guest::Tested& t : guest.functions) {
        Function f;
        f.address = t.key;
        p.functions.push_back(std::move(f));
    }
    Segment s;
    s.name = "code";
    s.address = random_guest::kCode;
    s.size = guest.code.size();
    s.execute = true;
    s.bytes = std::move(guest.code);
    std::printf("%s: %zu functions in %zu bytes\n", name, p.functions.size(), s.bytes.size());
    p.segments.push_back(std::move(s));
    std::string error;
    if (save(p, folder / name, &error)) return true;
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return false;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        return write(argv[1], Isa::V4T, "random4") && write(argv[1], Isa::V5TE, "random5") ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }
}
