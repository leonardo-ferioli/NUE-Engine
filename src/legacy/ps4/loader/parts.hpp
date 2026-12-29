// The steps of parse_module, in their order. Each checks what it reads, and leaves in `error` what is wrong.
#pragma once
#include "container.hpp"
#include "nue_legacy/ps4/loader/module_file.hpp"

#include <string_view>

namespace nue::legacy::ps4::loader {

// segments.cpp: every program header, the extent of the image, the entry point, and the places that a program header of their own names
bool read_segments(const Container& c, ModuleFile& m, std::string& error);
bool read_initialised(const Container& c, const ModuleFile& m, uint64_t vaddr, void* out, uint64_t bytes);       // bytes of the image before any relocation

// dynamic.cpp: the dynamic table. Its strings, symbols and relocations are behind the program header kDynlibData, which is not a part of the image.
struct Table { uint64_t offset = 0, bytes = 0; bool there = false; };
struct Tables {
    Bytes data;
    Bytes strings;
    Table symbols, relocations, jump_relocations;
    std::vector<NamedId> own;                          // the module's own id, among those of the modules it needs
    bool text(uint64_t offset, std::string& out) const;                    // a string that ends inside the table
};
bool read_dynamic(const Container& c, ModuleFile& m, Tables& tables, std::string& error);

// symbols.cpp
bool read_symbols(const Container& c, const Tables& tables, ModuleFile& m, std::string& error);
bool read_relocations(const Container& c, const Tables& tables, ModuleFile& m, std::string& error);

}  // namespace nue::legacy::ps4::loader
