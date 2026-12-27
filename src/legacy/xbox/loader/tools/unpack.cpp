// nue_xbox_unpack: from a title's executable or disc image to the program folders nue_x86_recomp reads.
#include "unpack.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace {
int usage() {
    std::fprintf(stderr,
                 "usage: nue_xbox_unpack <default.xbe> <folder> [name]       the program folder of an executable\n"
                 "       nue_xbox_unpack <image> <folder> [name] [--only <path on the disc>]\n"
                 "                                                           of the executable on a disc; of several, each in a folder of its own\n"
                 "       nue_xbox_unpack --list <image>                      the files of a disc\n"
                 "       nue_xbox_unpack --extract <image> <folder>          writes them\n");
    return 2;
}
}  // namespace

int main(int argc, char** argv) {
    using namespace nue::legacy::xbox::loader::tool;
    std::vector<std::filesystem::path> paths;
    std::string mode, only;
    for (int n = 1; n < argc; ++n) {
        const std::string argument = argv[n];
        if (argument == "--list" || argument == "--extract") mode = argument;
        else if (argument == "--only" && n + 1 < argc) only = utf8(argv[++n]);
        else if (argument.starts_with("--")) return usage();
        else paths.emplace_back(argv[n]);
    }
    if (!mode.empty() && !only.empty()) return usage();
    if (mode == "--list") return paths.size() == 1 ? list_disc(paths[0]) : usage();
    if (mode == "--extract") return paths.size() == 2 ? extract_disc(paths[0], paths[1]) : usage();
    if (paths.size() < 2 || paths.size() > 3) return usage();
    const std::string name = paths.size() > 2 ? utf8(paths[2]) : std::string();

    std::ifstream in(paths[0], std::ios::binary);
    if (!in) return std::fprintf(stderr, "ERROR: cannot read %s\n", utf8(paths[0]).c_str()), 1;
    char magic[4] = {};
    in.read(magic, sizeof(magic));
    if (in.gcount() != 4 || std::memcmp(magic, "XBEH", 4) != 0) return unpack_disc(paths[0], paths[1], name, only);
    if (!only.empty()) return usage();
    in.seekg(0);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
    return unpack_program({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()}, utf8(paths[0]), paths[1], name.empty() ? "game" : name);
}
