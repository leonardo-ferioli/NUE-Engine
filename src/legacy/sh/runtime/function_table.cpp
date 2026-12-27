#include "nue_legacy/sh/function_table.hpp"

#include <algorithm>

namespace nue::legacy::sh {

FunctionTable::FunctionTable(uint32_t code_mask) : mask_(code_mask), directory_((size_t(code_mask) >> 12) + 1) {
    std::fill(std::begin(empty_), std::end(empty_), &missing_function);
    std::fill(directory_.begin(), directory_.end(), static_cast<CodePage>(empty_));
}

CodePage FunctionTable::page(uint32_t number) {
    if (directory_[number] == empty_) {
        owned_.push_back(std::make_unique<Function*[]>(2048));
        CodePage fresh = owned_.back().get();
        std::copy(std::begin(empty_), std::end(empty_), fresh);
        directory_[number] = fresh;
    }
    return directory_[number];
}

void FunctionTable::set(uint32_t address, Function* function) {
    const uint32_t a = address & mask_;
    page(a >> 12)[a >> 1 & 2047] = function ? function : &missing_function;
}

Function* FunctionTable::find(uint32_t address) const {
    const uint32_t a = address & mask_;
    Function* f = directory_[a >> 12][a >> 1 & 2047];
    return f == &missing_function ? nullptr : f;
}

void FunctionTable::add(const CodeSection& section) {
    remove(section.address, section.size);
    for (uint32_t i = 0; i < section.entry_count; ++i) set(section.address + section.entries[i].offset, section.entries[i].function);
    placed_.push_back(&section);
}

bool FunctionTable::holds(const CodeSection& section) const { return std::find(placed_.begin(), placed_.end(), &section) != placed_.end(); }

void FunctionTable::remove(uint32_t address, uint32_t bytes) {
    const uint64_t end = uint64_t(address) + bytes;
    for (uint64_t at = address & ~1u; at < end; at += 2) {
        const uint32_t a = uint32_t(at) & mask_;
        if (directory_[a >> 12] == empty_) { at = (at | 4095) - 1; continue; }        // the next page begins two further
        directory_[a >> 12][a >> 1 & 2047] = &missing_function;
    }
    std::erase_if(placed_, [&](const CodeSection* s) {
        if (((s->address - address) & mask_) >= bytes && ((address - s->address) & mask_) >= s->size) return false;          // does not touch the range
        for (uint32_t i = 0; i < s->entry_count; ++i) if (registered(*s, s->entries[i])) return false;
        return true;
    });
}

const CodeEntry* FunctionTable::containing(uint32_t address) const {
    for (const CodeSection* s : placed_) {
        const uint32_t offset = (address - s->address) & mask_;
        if (offset >= s->size) continue;
        const CodeEntry* last = s->entries + s->entry_count;
        const CodeEntry* it = std::upper_bound(s->entries, last, offset, [](uint32_t o, const CodeEntry& e) { return o < e.offset; });
        if (it != s->entries && offset - (it - 1)->offset < (it - 1)->size && registered(*s, *(it - 1))) return it - 1;
    }
    return nullptr;
}

bool FunctionTable::enter(Context& ctx, uint8_t* base) const {
    if (Function* f = find(ctx.pc)) { f(ctx, base); return true; }
    if (const CodeEntry* e = containing(ctx.pc)) {
        const uint32_t before = ctx.resumed;
        e->function(ctx, base);
        return ctx.resumed != before;          // the same: the address is not a label of that function, which came back without doing anything
    }
    return false;
}

}  // namespace nue::legacy::sh
