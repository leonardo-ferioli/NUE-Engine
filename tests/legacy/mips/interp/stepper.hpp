// The interpreter one word at a time, on registers made from a number, in a memory that is all device. For the tests that ask what single instructions are (coverage.hpp, registers.hpp).
#pragma once

#include "run.hpp"
#include "windows.hpp"

#include <cstring>
#include <string>

namespace nue::legacy::mips::test {

// 256 bytes that are everywhere, for the instruction and the one behind it. Everything else that a program does with memory goes to the host.
template <bool Big> struct Nowhere {
    static constexpr bool big_endian = Big, has_devices = true;
    static constexpr uint32_t code_mask = 0xFFFFFFFFu;
    static constexpr uint32_t fold(uint32_t address) { return address & 0xFFu; }
    static constexpr bool is_device(uint32_t) { return true; }
};

// What the interpreter leaves behind after one word, with registers and answers of the host made from a number
template <class Context, class Memory> class Stepper {
public:
    explicit Stepper(Profile profile) : interpreter_(nullptr, options(profile)) { host.memory = memory_; }
    // Whether it knows the word. The registers that are not in `same`, bit n for register n, are made from another number.
    bool step(uint32_t word, uint64_t seed, uint32_t same = ~0u) {
        host.clear();
        ctx = Context{};
        pending = {};
        if (seed) for (const Field& f : fields(ctx)) {
            const std::string name = f.name;
            if (name != "r" && name != "f" && name != "v" && name != "vf" && name != "vi" && name != "hi" && name != "lo") continue;
            uint8_t* const to = static_cast<uint8_t*>(const_cast<void*>(f.data));
            for (size_t k = name == "r" || name == "vf" || name == "vi" ? f.bytes : 0; k < f.count * f.bytes; ++k) to[k] = uint8_t(mixed(seed + (k >> 3)) >> (k & 7) * 8);          // register 0 of these is fixed
        }
        for (unsigned n = 1; n < 32; ++n) if (!(same >> n & 1)) {
            uint8_t* const to = reinterpret_cast<uint8_t*>(&ctx.r[n]);
            for (size_t k = 0; k < sizeof ctx.r[n]; ++k) to[k] = uint8_t(mixed(~seed + n + (k >> 3) * 32) >> (k & 7) * 8);
        }
        std::memcpy(before_, ctx.r, sizeof before_);
        ctx.host = &host;
        ctx.pc = 0;
        store_memory<Memory, uint32_t>(memory_, 0, word);
        store_memory<Memory, uint32_t>(memory_, 4, 0);
        interpreter_.step(ctx, memory_, pending);
        return host.unknown.empty();
    }
    // The general registers that have another value now, or get one when a load arrives
    uint32_t changed() const {
        uint32_t mask = pending.late ? 1u << pending.late : 0;
        for (unsigned n = 0; n < 32; ++n) if (std::memcmp(&before_[n], &ctx.r[n], sizeof ctx.r[n])) mask |= 1u << n;
        return mask;
    }
    // Whether the upper half of a register of 128 bits is as it was: most instructions of the Emotion Engine leave it alone
    bool upper_kept(unsigned n) const { return sizeof ctx.r[n] == 16 && !std::memcmp(reinterpret_cast<const uint8_t*>(&before_[n]) + sizeof ctx.r[n] / 2, reinterpret_cast<const uint8_t*>(&ctx.r[n]) + sizeof ctx.r[n] / 2, sizeof ctx.r[n] / 2); }
    Recorder<Context, Memory> host;
    Context ctx{};
    interp::Pending pending;
private:
    static InterpreterOptions options(Profile profile) {
        InterpreterOptions o;
        o.profile = profile;
        return o;
    }
    const Interpreter<Context, Memory> interpreter_;
    alignas(16) uint8_t memory_[512] = {};
    typename Context::Gpr before_[32] = {};
};

// What one word leaves for the next, the same or not
inline bool same(const interp::Pending& a, const interp::Pending& b) {
    return a.slot == b.slot && a.taken == b.taken && a.target == b.target && a.late == b.late && a.late_value == b.late_value && a.compared == b.compared;
}

}  // namespace nue::legacy::mips::test
