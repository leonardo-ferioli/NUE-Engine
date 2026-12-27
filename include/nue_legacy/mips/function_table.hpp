// How a guest address becomes a host function. Two levels: one page of 1024 slots for each 4 KiB of guest addresses that hold code, and a directory of pages. An empty slot is
// never null: it holds missing_function, which asks the bridge (Host::missing), so a call through a pointer is two loads and a call, with no test.
//
//   FunctionTable<R3000Context> table(Memory::code_mask);
//   table.attach(ctx);                              every context that runs this code
//   table.add(module.sections[0], address);         the section's bytes are in guest memory at `address` now
//   table.set(0xA0, &host_function);                one address
//   table.remove(address, bytes);                   those bytes are about to change
//
// Not thread safe: change it on the guest's thread, between two guest functions.
#pragma once

#include "nue_legacy/mips/host.hpp"
#include "nue_legacy/mips/module.hpp"

#include <algorithm>
#include <memory>
#include <vector>

namespace nue::legacy::mips {

// The slot of `address`, for generated code.
template <uint32_t CodeMask, class Context> inline Function<Context>* lookup(const Context& ctx, uint32_t address) {
    const uint32_t a = address & CodeMask;
    return ctx.code[a >> 12][a >> 2 & 1023];
}

template <class Context> class FunctionTable {
public:
    struct Placed { const CodeSection<Context>* section; uint32_t address; };

    explicit FunctionTable(uint32_t code_mask) : mask_(code_mask), directory_((size_t(code_mask) >> 12) + 1) {
        std::fill(std::begin(empty_), std::end(empty_), &missing_function<Context>);
        std::fill(directory_.begin(), directory_.end(), static_cast<CodePage<Context>>(empty_));
    }
    FunctionTable(const FunctionTable&) = delete;
    FunctionTable& operator=(const FunctionTable&) = delete;

    void attach(Context& ctx) const { ctx.code = directory_.data(); }
    uint32_t mask() const { return mask_; }

    void set(uint32_t address, Function<Context>* function) {
        const uint32_t a = address & mask_;
        page(a >> 12)[a >> 2 & 1023] = function ? function : &missing_function<Context>;
    }
    // Null when nothing is registered at exactly this address.
    Function<Context>* find(uint32_t address) const {
        const uint32_t a = address & mask_;
        Function<Context>* f = directory_[a >> 12][a >> 2 & 1023];
        return f == &missing_function<Context> ? nullptr : f;
    }

    // Registers every function of the section, whose bytes are at `address`. What was there before is forgotten. A relocatable section learns its address, and is no longer where it was.
    void add(const CodeSection<Context>& section, uint32_t address) {
        if (section.placed) for (size_t i = 0; i < placed_.size(); ++i) if (placed_[i].section == &section) { remove(placed_[i].address, section.size); break; }
        remove(address, section.size);
        for (uint32_t i = 0; i < section.entry_count; ++i) set(address + section.entries[i].offset, section.entries[i].function);
        if (section.placed) *section.placed = address;
        placed_.push_back({&section, address});
    }
    // Registers the import stubs of a module: a call through a pointer to one finds the host function. After bind_imports.
    void add_imports(const CodeModule<Context>& module) {
        for (uint32_t i = 0; i < module.import_count; ++i) if (module.imports[i].address) set(module.imports[i].address, module.import_slots[i]);
    }
    // Forgets the functions that begin in [address, address + bytes). A section stays known while one of its functions is still there.
    void remove(uint32_t address, uint32_t bytes) {
        for (uint32_t at = address & ~3u; at - address < bytes || at < address; at += 4) {
            const uint32_t a = at & mask_;
            if (directory_[a >> 12] == empty_) { at = (at | 4095u) - 3; continue; }
            directory_[a >> 12][a >> 2 & 1023] = &missing_function<Context>;
        }
        std::erase_if(placed_, [&](const Placed& p) {
            if (p.address - address >= bytes && address - p.address >= p.section->size) return false;          // does not touch the range
            for (uint32_t i = 0; i < p.section->entry_count; ++i) if (registered(p, p.section->entries[i])) return false;
            return true;
        });
    }
    const std::vector<Placed>& placed() const { return placed_; }

    // The function whose code contains `address` and that can be entered there. Null when no section that is in memory has it.
    const CodeEntry<Context>* containing(uint32_t address) const {
        for (const Placed& p : placed_) {
            const uint32_t offset = (address - p.address) & mask_;
            if (offset >= p.section->size || !p.section->resumable) continue;
            const CodeEntry<Context>* first = p.section->entries;
            const CodeEntry<Context>* last = first + p.section->entry_count;
            const CodeEntry<Context>* it = std::upper_bound(first, last, offset, [](uint32_t o, const CodeEntry<Context>& e) { return o < e.offset; });
            if (it != first && offset - (it - 1)->offset < (it - 1)->size && registered(p, *(it - 1))) return it - 1;
        }
        return nullptr;
    }

    // Goes on from ctx.pc: a function that starts there, or the one that contains the address (code made with checked_returns looks at ctx.pc when it is entered). False: nothing that is in memory
    // can be entered there, and nothing ran.
    // The bridge's Host::missing asks this first. Generated code finds a function by its first address only, so a `jr` into the middle of one (a coroutine, the way back from an exception, longjmp
    // written by hand) arrives there.
    bool enter(Context& ctx, uint8_t* base) const {
        if (Function<Context>* f = find(ctx.pc)) { f(ctx, base); return true; }
        if (const CodeEntry<Context>* e = containing(ctx.pc)) {
            const uint32_t before = ctx.resumed;
            e->function(ctx, base);
            return ctx.resumed != before;          // the same: the address is not a label of that function, which came back without doing anything
        }
        return false;
    }
    void dispatch(Context& ctx, uint8_t* base) const { if (!enter(ctx, base)) ctx.host->missing(ctx, base); }
    void run(Context& ctx, uint8_t* base, uint32_t until) const { while (ctx.pc != until) dispatch(ctx, base); }

private:
    bool registered(const Placed& p, const CodeEntry<Context>& e) const { return find(p.address + e.offset) == e.function; }
    CodePage<Context> page(uint32_t number) {
        if (directory_[number] == empty_) {
            owned_.push_back(std::make_unique<Function<Context>*[]>(1024));
            CodePage<Context> fresh = owned_.back().get();
            std::copy(std::begin(empty_), std::end(empty_), fresh);
            directory_[number] = fresh;
        }
        return directory_[number];
    }

    uint32_t mask_;
    Function<Context>* empty_[1024];
    std::vector<CodePage<Context>> directory_;
    std::vector<std::unique_ptr<Function<Context>*[]>> owned_;
    std::vector<Placed> placed_;
};

}  // namespace nue::legacy::mips
