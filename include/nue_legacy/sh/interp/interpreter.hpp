// The same instructions as nue_sh_recomp translates, one at a time from guest memory: the reference of the recompiler's tests, and what a port may let run code that nobody saw when it was made. It uses the
// operations of nue_legacy/sh/ops, so it cannot disagree with generated code about what an instruction does, only about which one runs when.
//
//   const Interpreter interpreter(Profile::sh2, make_access<saturn::Memory>());
//   interpreter.run(ctx, base, kHostReturn);
#pragma once

#include "nue_legacy/sh/memory.hpp"

namespace nue::legacy::sh::interp {

// How the interpreter reaches guest memory: the console's Memory structure behind two functions, so that one compiled interpreter serves both consoles.
struct Access {
    uint64_t (*load)(Context& ctx, uint8_t* base, uint32_t address, unsigned bytes) = nullptr;                    // 1, 2 or 4
    void (*store)(Context& ctx, uint8_t* base, uint32_t address, uint64_t value, unsigned bytes) = nullptr;
};
template <class M> inline Access make_access() {
    Access a;
    a.load = [](Context& ctx, uint8_t* base, uint32_t address, unsigned bytes) -> uint64_t {
        return bytes == 1 ? load_inner<M, uint8_t>(ctx, base, address) : bytes == 2 ? load_inner<M, uint16_t>(ctx, base, address) : load_inner<M, uint32_t>(ctx, base, address);
    };
    a.store = [](Context& ctx, uint8_t* base, uint32_t address, uint64_t value, unsigned bytes) {
        if (bytes == 1) store_inner<M, uint8_t>(ctx, base, address, uint8_t(value));
        else if (bytes == 2) store_inner<M, uint16_t>(ctx, base, address, uint16_t(value));
        else store_inner<M, uint32_t>(ctx, base, address, uint32_t(value));
    };
    return a;
}

class Interpreter {
public:
    Interpreter(Profile profile, const Access& access) : profile_(profile), access_(access) {}

    // One instruction at ctx.pc, a delayed jump together with its slot. ctx.cycles grows by one for each. A word that is no instruction of the processor stops the program (machine::fatal).
    void step(Context& ctx, uint8_t* base) const;
    // Until ctx.pc is `until`, the processor is parked, or `leave` says yes to the address (code that was translated begins there; null: never). Asks Host::checkpoint when ctx.cycles reaches ctx.yield_at.
    void run(Context& ctx, uint8_t* base, uint32_t until, bool (*leave)(void* user, uint32_t address) = nullptr, void* user = nullptr) const;

private:
    Profile profile_;
    Access access_;
};

}  // namespace nue::legacy::sh::interp
