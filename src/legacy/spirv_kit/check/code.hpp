// What each instruction takes and returns. An operand is counted from 1, as it stands after the instruction's result.
#pragma once
#include "check/check.hpp"

namespace nue::legacy::spirv::detail {

class CodeCheck {
public:
    CodeCheck(const Program& p, const Routine& r) : p_(p), r_(r) {}
    void run();

private:
    // code.cpp
    [[noreturn]] void wrong(const std::string& text) const { fail(*in_, text); }
    [[noreturn]] void wrong_operand(uint32_t n, const std::string& wanted) const;
    Id id(uint32_t n) const { return in_->args[n - 1]; }
    Id type_id(uint32_t n) const;                             // of a value; anything else is refused
    const Type& type(uint32_t n) const { return p_.type(type_id(n)); }
    Numbers numbers_of(uint32_t n) const { return numbers(p_, type_id(n)); }
    Numbers result(Kind kind) const;                          // refuses a result of other numbers
    void exactly(uint32_t n, Id type) const;
    void numeric(uint32_t n, Kind kind, uint32_t count) const;      // of either sign
    uint32_t constant_number(uint32_t n) const;
    bool control();
    // code_arithmetic.cpp
    bool arithmetic();
    bool comparison();
    bool bits();
    bool matrix();
    void wide(bool is_signed);
    // code_composite.cpp
    bool composite();
    Id reach(uint32_t n, Id type, uint32_t from) const;       // what the numbers from operand `from` on lead to
    void shuffle();
    void construct();
    // code_memory.cpp
    bool memory();
    bool atomic();
    void access_chain();
    const Type& pointee(uint32_t n) const;
    void writable(uint32_t n) const;
    // code_images.cpp
    bool image();
    void sample();
    void image_operands(uint32_t n, const Type& image) const;
    void coordinates(uint32_t n, const Type& image, Kind kind, uint32_t more) const;
    void texel(Id type, const Type& image) const;
    void query();
    const Type& image_type(uint32_t n, bool with_sampler) const;
    // code_glsl.cpp
    bool extended();

    const Program& p_;
    const Routine& r_;
    const Instruction* in_ = nullptr;
    std::set<Id> read_only_;                                  // pointers into what may not be written
};

}  // namespace nue::legacy::spirv::detail
