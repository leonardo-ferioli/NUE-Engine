// Where the functions of one module begin, for one look at two words: a bit for each instruction, and how many functions there are before each 32 of them. It takes 8 bytes
// for 128 bytes of code, and the module's own list of functions gives the rest.
#pragma once
#include "nue_legacy/arm/a64/module.hpp"

#include <atomic>

namespace nue::legacy::arm::a64_run {

class Table {
public:
    explicit Table(const A64Module& module);                                // stops when the list is not what the recompiler writes
    bool still(const A64Module& module) const;                              // nobody changed the module since
    const A64Module& module() const { return *module_; }

    A64Function at(uint32_t offset) const {                                 // offset: below image_bytes
        const uint64_t line = lines_[offset >> 7];
        const uint32_t instruction = offset >> 2 & 31, starts = uint32_t(line);
        if ((offset & 3) || !(starts >> instruction & 1)) return nullptr;
        return entries_[(line >> 32) + uint32_t(__builtin_popcount(starts & ((1u << instruction) - 1)))].function;
    }
    // The host has a function of its own at an address of this module: then its table is asked first.
    mutable std::atomic<bool> replaced{false};
private:
    const uint64_t* lines_;
    const A64Entry* entries_;
    const A64Module* module_;
    uint32_t entry_count_, image_bytes_;
    std::unique_ptr<uint64_t[]> storage_;
};

}  // namespace nue::legacy::arm::a64_run
