// The names under which the disassembler shows the ids of a module.
#pragma once
#include "nue_legacy/spirv_kit/module.hpp"

#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>

namespace nue::legacy::spirv::text {

std::string float_text(uint32_t bits);                        // the shortest that reads back as the same number: "0.1", "-0", "inf", "nan(0x7fc00000)"

class Names {
public:
    // Every instruction once, in the order of the module. Types and constants get a name that says what they are, unless OpName gave them one before.
    void learn(uint32_t op, Id type, Id result, std::span<const uint32_t> args);

    std::string show(Id id) const { return "%" + plain(id); }
    std::string number(Id type, std::span<const uint32_t> words) const;      // of a constant of this type
    bool is_glsl(Id set) const { return set == glsl_; }

private:
    struct Number { bool is_float = false, is_signed = false; uint32_t bits = 32; };

    std::string plain(Id id) const;
    void give(Id id, std::string name);
    void name_type(uint32_t op, Id id, std::span<const uint32_t> args);

    std::map<Id, std::string> names_;
    std::set<std::string> taken_;
    std::map<Id, Number> numbers_;                            // types of numbers
    std::map<Id, std::string> lengths_;                       // constants, as an array's type names them
    Id glsl_ = 0;
};

}  // namespace nue::legacy::spirv::text
