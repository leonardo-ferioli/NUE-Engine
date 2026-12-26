// nue_x64_recomp: an x86-64 executable of a console in, C++ out. See src/legacy/x64/README.md.
#include "recompile.h"

#include <cstdio>

int main(int argc, char** argv) {
    nue::x64recomp::Config config;
    std::string error;
    if (!nue::x64recomp::parse_command_line(argc, argv, config, error)) {
        if (!error.empty()) std::fprintf(stderr, "ERROR: %s\n", error.c_str());
        std::fputs(nue::x64recomp::usage(), stderr);
        return 2;
    }
    return nue::x64recomp::recompile(config);
}
