// The guest: each program of the cases as a function, one after the other.
#include "cases.hpp"
#include "nue_legacy/arm/program.hpp"

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    using namespace nue::legacy::arm;
    if (argc != 2) return 2;
    Program guest;
    guest.name = "guest";
    guest.isa = Isa::A64;
    guest.relocatable = true;
    Segment text;
    text.name = "text";
    text.execute = true;
    const known_test::Cases cases;
    for (size_t k = 0; k < cases.programs.size(); ++k) {
        const known_test::Program& p = cases.programs[k];
        guest.functions.push_back({text.bytes.size(), p.words.size() * 4, "case_" + std::to_string(k), false});
        for (const uint32_t w : p.words) for (uint32_t n = 0; n < 4; ++n) text.bytes.push_back(uint8_t(w >> 8 * n));
        while (text.bytes.size() & 15) text.bytes.push_back(0);
    }
    text.size = text.bytes.size();
    guest.segments.push_back(std::move(text));
    std::string error;
    if (save(guest, std::string(argv[1]) + "/guest", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
