// Which of the programs that were translated is in memory now. A game reads a program file from the disc and jumps into it; nothing says which one it was except its bytes. The bridge tells the catalogue when
// memory was written that may hold code (the end of a transfer, a cache purge), and asks it when a call finds nothing.
#pragma once

#include "nue_legacy/sh/function_table.hpp"

#include <functional>

namespace nue::legacy::sh {

class CodeCatalogue {
public:
    // The bytes of guest memory at an address that a section names, or null when they are not all memory.
    using Memory = std::function<const uint8_t*(uint32_t address, uint32_t bytes)>;
    CodeCatalogue(FunctionTable& table, Memory memory) : table_(table), memory_(std::move(memory)) {}

    // Every section of the module becomes known; the resident ones are registered at once. The module must outlive the catalogue.
    void add(const CodeModule& module);
    // Bytes in [address, address + bytes) changed. Sections there that are registered and whose code is no longer theirs are forgotten (their data may be anything); known ones whose code is all there now are
    // registered. Resident ones are left alone.
    // Returns how many were registered.
    unsigned changed(uint32_t address, uint32_t bytes);
    // Nothing is registered at `address`: registers the known section whose bytes are there now. False when there is none.
    bool arrive(uint32_t address);
    const std::vector<const CodeSection*>& known() const { return known_; }

private:
    bool present(const CodeSection& section) const;
    FunctionTable& table_;
    Memory memory_;
    std::vector<const CodeSection*> known_;
};

}  // namespace nue::legacy::sh
