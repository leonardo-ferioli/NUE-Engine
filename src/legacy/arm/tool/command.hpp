// The program nue_arm_recomp without its main(): tests run it as it is.
#pragma once
#include <string>
#include <vector>

namespace nue::legacy::arm::tool {

struct Said { std::string out, err; };                  // what it writes to its standard output and to its standard error

// `arguments` without the name of the program. The answer is the exit code: 0, 1 when something is wrong with the options, the program or the code, 2 when it was called
// the wrong way.
int command(const std::vector<std::string>& arguments, Said& said);

}  // namespace nue::legacy::arm::tool
