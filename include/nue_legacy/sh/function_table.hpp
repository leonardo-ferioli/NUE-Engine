// How a guest address becomes a host function. Two levels: one page of 2048 slots for each 4 KiB of guest addresses that hold code, and a directory of pages. An empty slot is never null: it holds
// missing_function, which asks the bridge (Host::missing), so a call through a pointer is two loads and a call, with no test.
//
//   FunctionTable table(Memory::code_mask);
//   table.attach(ctx);                              every processor that runs this code
//   table.add(module.sections[0]);                  the section's bytes are in guest memory now
//   table.set(0x8C0000B0, &host_function);          one address: a service of the boot ROM
//   table.remove(address, bytes);                   those bytes are about to change
//
// Not thread safe: change it on the guest's thread, between two guest functions.
#pragma once

#include "nue_legacy/sh/host.hpp"
#include "nue_legacy/sh/module.hpp"

#include <memory>
#include <vector>

namespace nue::legacy::sh {

// The slot of `address`, for generated code.
template <uint32_t CodeMask> inline Function* lookup(const Context& ctx, uint32_t address) {
    const uint32_t a = address & CodeMask;
    return ctx.code[a >> 12][a >> 1 & 2047];
}

class FunctionTable {
public:
    // `code_mask`: Memory::code_mask, ones from bit 0 up.
    explicit FunctionTable(uint32_t code_mask);
    FunctionTable(const FunctionTable&) = delete;
    FunctionTable& operator=(const FunctionTable&) = delete;

    void attach(Context& ctx) const { ctx.code = directory_.data(); }
    uint32_t mask() const { return mask_; }

    void set(uint32_t address, Function* function);                              // null: forgets it
    Function* find(uint32_t address) const;                                      // null when nothing is registered at exactly this address

    // Registers every function of the section at its address. What was there before is forgotten.
    void add(const CodeSection& section);
    // Forgets the functions that begin in [address, address + bytes). A section stays known while one of its functions is still there.
    void remove(uint32_t address, uint32_t bytes);
    const std::vector<const CodeSection*>& placed() const { return placed_; }
    bool holds(const CodeSection& section) const;

    // The function whose code contains `address`. Null when no section that is in memory has it.
    const CodeEntry* containing(uint32_t address) const;

    // Goes on from ctx.pc: a function that starts there, or the one that contains the address. False: nothing that is in memory can be entered there, and nothing ran. Host::missing asks this first.
    bool enter(Context& ctx, uint8_t* base) const;
    // One function, from ctx.pc, until it returns or is left: how a bridge calls an interrupt handler. Not a loop: when the handler goes to another task, the frames under it return and the loop below goes on.
    void once(Context& ctx, uint8_t* base) const { if (!enter(ctx, base)) ctx.host->missing(ctx, base); }
    // Until ctx.pc is `until` or the processor is parked.
    void run(Context& ctx, uint8_t* base, uint32_t until) const { while (ctx.pc != until && ctx.pc != kParked) once(ctx, base); }

private:
    bool registered(const CodeSection& section, const CodeEntry& e) const { return find(section.address + e.offset) == e.function; }
    CodePage page(uint32_t number);

    uint32_t mask_;
    Function* empty_[2048];
    std::vector<CodePage> directory_;
    std::vector<std::unique_ptr<Function*[]>> owned_;
    std::vector<const CodeSection*> placed_;
};

}  // namespace nue::legacy::sh
