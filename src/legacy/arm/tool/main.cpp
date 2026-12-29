// nue_arm_recomp <options.toml>: a program folder (nue_legacy/arm/program.hpp) -> C++. README.md of src/legacy/arm has the options.
#include "tool/command.hpp"

#include <cstdio>

int main(int argc, char** argv) {
    nue::legacy::arm::tool::Said said;
    const int code = nue::legacy::arm::tool::command({argv + 1, argv + argc}, said);
    std::fputs(said.err.c_str(), stderr);
    std::fputs(said.out.c_str(), stdout);
    return code;
}
