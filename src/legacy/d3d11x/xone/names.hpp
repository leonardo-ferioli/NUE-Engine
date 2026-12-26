// Tables of functions for the title. A slot nobody fills has a function too: it stops the title with the interface's and the method's name (or, while probing, says it
// once and returns 0).
#pragma once
#include "nue_legacy/xone/com.hpp"
#include <span>
#include <string>
#include <vector>

namespace nue::d3d11x::xone {
namespace abi = nue::legacy::xone;

const char* keep(std::string text);                             // lives as long as the process
uint64_t missing(const char* name);                             // `name` lives as long as the process
void not_done(const char* what);                                // the same from inside a function: stops, or logs once and returns

class TableBuilder {
public:
    TableBuilder(std::string interface_name, uint32_t slots, std::span<const char* const> method_names = {}, uint32_t first_name = 0);
    template <class I, auto M> TableBuilder& set(uint32_t slot, const char* name) { return put(slot, name, &abi::detail::Method<I, M>::run); }
    const uint64_t* finish();                                   // the table lives as long as the process
    uint64_t operator[](uint32_t slot) const { return slots_[slot]; }
private:
    TableBuilder& put(uint32_t slot, const char* name, X64Function* f);
    std::string interface_;
    std::vector<uint64_t> slots_;
};

extern const std::span<const char* const> kContextMethods;      // from slot 8 of the console's contexts

}  // namespace nue::d3d11x::xone
