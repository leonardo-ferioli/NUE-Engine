// What the makers of both kinds of program share: names for C++, and the places where functions begin, each of them once.
#pragma once
#include "nue_legacy/ppc/program.hpp"

#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace nue::legacy::dol::loader {

// The generated functions are called <name>_<address>.
std::string identifier(std::string_view name);
// Is there an instruction? `section`: kPpcAbsolute in a program with addresses.
bool code_at(const ppc::Program& program, uint32_t section, uint32_t address);

class Seeds {
public:
    explicit Seeds(ppc::Program& program) : program_(program) {}
    // False: there is no code. Of several symbols at one place the name of the first stays, and the largest size.
    bool add(uint32_t section, uint32_t address, uint32_t size, std::string_view name);
    void finish();                          // into program.functions, in the order of their places
private:
    ppc::Program& program_;
    std::map<std::pair<uint32_t, uint32_t>, ppc::FunctionSeed> all_;
};

}  // namespace nue::legacy::dol::loader
