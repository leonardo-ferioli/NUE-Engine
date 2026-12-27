// The symbols of the output. A function is called sub_XXXXXXXX, or what somebody called it, as far as that can be the name of a function in a C++ program: other characters become `_`, and a name that the host's own
// libraries have, or a word of the language, gets `guest_` in front (a guest's `memcpy` must not take the place of the host's). When two functions would have the same symbol, which is the rule for programs that are
// loaded at the same address, the later ones begin with the name of their section.
#pragma once

#include "analyse/analysis.hpp"

namespace nue::legacy::sh::recomp {

class Names {
public:
    Names(const Program& program, const Config& config, const Analysis& analysis);
    const std::string& of(size_t function) const { return names_[function]; }      // the function that a port may replace; `<name>_original` is what the tool wrote
    const std::string& module() const { return module_; }

    static std::string identifier(const std::string& text);
    static bool taken_by_the_host(const std::string& name);                        // out_reserved.cpp

private:
    std::vector<std::string> names_;
    std::string module_;
};

}  // namespace nue::legacy::sh::recomp
