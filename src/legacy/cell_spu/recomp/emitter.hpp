// Writes the C++ of one function. translate.cpp drives it: a head, and then every instruction in the order of its address.
#pragma once
#include "recomp/registers.hpp"

#include <fmt/format.h>

#include <iterator>
#include <utility>

namespace nue::legacy::cell_spu::tool {

class Emitter {
public:
    Emitter(const Unit& unit, const Function& function) : u_(unit), f_(function), use_(unit, function) {}
    std::string text();

private:
    // ---- translate.cpp
    void head();
    void instruction(size_t n);
    void mark_labels();
    template <class... T> void line(fmt::format_string<T...> format, T&&... values) {
        out_.append(depth_ * 4, ' ');
        fmt::format_to(std::back_inserter(out_), format, std::forward<T>(values)...);
        out_ += '\n';
    }
    std::string place(uint32_t address) const { return u_.place(address); }
    static std::string label(uint32_t address) { return fmt::format("at_{:05X}", address); }

    // ---- compute.cpp: what stands in ops.h
    bool compute(const isa::Insn& n);               // false: none of these
    bool memory(const isa::Insn& n, uint32_t at);

    // ---- control.cpp
    void control(size_t n, const isa::Insn& insn, uint32_t at, Flow flow);          // the instruction, and what follows it when that is not the next line
    void ask_host(size_t n, const isa::Insn& insn, uint32_t at);
    void jump(size_t n, const isa::Insn& insn, uint32_t at);                        // through a register
    void call(size_t n, const isa::Insn& insn, uint32_t at);
    void call_register(size_t n, const isa::Insn& insn, uint32_t at, Flow flow);
    void go(const Way& way, const Registers& dirty);                                // and nothing comes after it
    void go_on(size_t n);                                                           // to the next instruction, unless it is the next line anyway
    void give_back(const Registers& registers);
    void take(const Registers& registers);
    std::string call_of(const Function& target, uint32_t back) const;
    std::string offset_from(const char* pc) const;                                  // what a switch over places looks at: pc, less the base of a relocatable image

    const Unit& u_;
    const Function& f_;
    RegisterUse use_;
    Words labels_;
    std::string out_;
    size_t depth_ = 1;
};

std::string stores_of(const Registers& registers);  // "ctx.r[3] = r3; ctx.r[4] = r4;"
std::string condition(const isa::Insn& insn);        // of a branch, or of an assert: "spu_not_zero(r3)"

}  // namespace nue::legacy::cell_spu::tool
