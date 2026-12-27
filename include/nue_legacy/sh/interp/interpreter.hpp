// The same instructions as nue_sh_recomp translates, one at a time from guest memory: the reference of the recompiler's tests, and what a port may let run code that nobody saw when it was made. It uses the
// operations of nue_legacy/sh/ops, so it cannot disagree with generated code about what an instruction does, only about which one runs when.
//
//   const Interpreter interpreter(Profile::sh2, make_access<saturn::Memory>());
//   interpreter.run(ctx, base, kHostReturn);
//
// It runs in the guest's floating point mode, as generated code does: a bridge that calls it from a function of its own puts enter_guest(ctx) before it and leave_guest(ctx) after it (rounding.hpp). Inside of
// Host::missing the mode is the guest's already.
#pragma once

#include "nue_legacy/sh/memory.hpp"

namespace nue::legacy::sh::interp {

// How the interpreter reaches guest memory: the console's Memory structure behind two functions, so that one compiled interpreter serves both consoles. The program's words are read in the same way.
struct Access {
    // 1, 2, 4 or 8 bytes. 8 are two floating point registers, the first of them in the high half whatever the byte order: in memory it is at the lower address, and a device gets both at once (ops/fpu.hpp)
    uint64_t (*load)(Context& ctx, uint8_t* base, uint32_t address, unsigned bytes) = nullptr;
    void (*store)(Context& ctx, uint8_t* base, uint32_t address, uint64_t value, unsigned bytes) = nullptr;
};
template <class M> inline uint64_t load_two(Context& ctx, const uint8_t* base, uint32_t address) {
    uint32_t first = 0, second = 0;
    if (const uint8_t* p = M::inner(ctx, address)) { first = sh::detail::load_at<M, uint32_t>(p); second = sh::detail::load_at<M, uint32_t>(p + 4); }
    else if (M::direct(address)) { first = load_memory<M, uint32_t>(base, address); second = load_memory<M, uint32_t>(base, address + 4); }
    else return ctx.host->read(ctx, address, 8);
    return uint64_t(first) << 32 | second;
}
template <class M> inline void store_two(Context& ctx, uint8_t* base, uint32_t address, uint64_t value) {
    const uint32_t first = uint32_t(value >> 32), second = uint32_t(value);
    if (uint8_t* p = M::inner(ctx, address)) { sh::detail::store_at<M, uint32_t>(p, first); sh::detail::store_at<M, uint32_t>(p + 4, second); }
    else if (M::direct(address)) { store_memory<M, uint32_t>(base, address, first); store_memory<M, uint32_t>(base, address + 4, second); }
    else ctx.host->write(ctx, address, value, 8);
}
template <class M> inline Access make_access() {
    Access a;
    a.load = [](Context& ctx, uint8_t* base, uint32_t address, unsigned bytes) -> uint64_t {
        return bytes == 1 ? load_inner<M, uint8_t>(ctx, base, address) : bytes == 2 ? load_inner<M, uint16_t>(ctx, base, address) : bytes == 4 ? load_inner<M, uint32_t>(ctx, base, address) : load_two<M>(ctx, base, address);
    };
    a.store = [](Context& ctx, uint8_t* base, uint32_t address, uint64_t value, unsigned bytes) {
        if (bytes == 1) store_inner<M, uint8_t>(ctx, base, address, uint8_t(value));
        else if (bytes == 2) store_inner<M, uint16_t>(ctx, base, address, uint16_t(value));
        else if (bytes == 4) store_inner<M, uint32_t>(ctx, base, address, uint32_t(value));
        else store_two<M>(ctx, base, address, value);
    };
    return a;
}

// Where the program went with an instruction: for whoever follows its calls (fall_back.hpp).
struct Went {
    enum Where : uint8_t {
        on,                                    // to the next instruction
        branch,                                // to a place that the jump names
        jump,                                  // to where a register points: a function, or a return that the program wrote by hand
        call,                                  // to a function that comes back to `back`: a call, or a trap that the guest's own handler answers
        away,                                  // to where PR or the end of an exception says, or to where the host sent the processor
    } where = on;
    uint32_t back = 0;
};

class Interpreter {
public:
    Interpreter(Profile profile, const Access& access) : profile_(profile), access_(access) {}

    // One instruction at ctx.pc, a delayed jump together with its slot. ctx.cycles grows by what they cost in generated code: one each, two for a product. After a write of SR the host is asked
    // (Host::checkpoint); in a slot the next checkpoint comes at once, as after `rte`. A word that is no instruction of the processor stops the program (machine::fatal), and so does one that cannot stand in a slot.
    void step(Context& ctx, uint8_t* base) const { advance(ctx, base); }
    // The same, and says where the program went.
    Went advance(Context& ctx, uint8_t* base) const;
    // Until ctx.pc is `until`, the processor is parked, or `leave` says yes to the address (code that was translated begins there; null: never). Asks Host::checkpoint when ctx.cycles reaches ctx.yield_at, before any
    // instruction but one in a slot: a host may enter an interrupt there (enter_interrupt) and just return, the handler is interpreted like everything else.
    void run(Context& ctx, uint8_t* base, uint32_t until, bool (*leave)(void* user, uint32_t address) = nullptr, void* user = nullptr) const;

    Profile profile() const { return profile_; }

private:
    Profile profile_;
    Access access_;
};

}  // namespace nue::legacy::sh::interp
