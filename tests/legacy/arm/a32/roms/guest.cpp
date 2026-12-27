// The images as program folders: our own twice, once with a test that fails, and the two of gba-tests when CMake knows where they are.
#include "a32/roms/own.hpp"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace nue::legacy::arm;

static bool write(const std::filesystem::path& folder, const char* name, std::vector<uint8_t> image) {
    std::string error = "an empty image";
    if (!image.empty() && save(roms::program_of(name, std::move(image)), folder / name, &error)) return true;
    std::fprintf(stderr, "ERROR: %s: %s\n", name, error.c_str());
    return false;
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::filesystem::path folder = argv[1];
    try {
        if (!write(folder, "rom_own", roms::own(false)) || !write(folder, "rom_wrong", roms::own(true))) return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }
#ifdef NUE_ARM_TEST_ROMS
    for (const char* name : {"arm", "thumb"}) {
        std::ifstream in(std::filesystem::path(NUE_ARM_TEST_ROMS) / (std::string(name) + ".gba"), std::ios::binary);
        if (!write(folder, (std::string("rom_") + name).c_str(), {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()})) return 1;
    }
#endif
    return 0;
}
