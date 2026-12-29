// For the tests of run(): a machine that writes down what it is asked and can change the local store under the program, and images whose functions the tests write by hand, as
// nue_spu_recomp would.
#pragma once
#include "nue_legacy/cell_spu/code.h"
#include "nue_legacy/cell_spu/ops/control.h"
#include "nue_test.h"
#include "spu_asm.hpp"

#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::cell_spu::test {

struct Machine final : SPUHost {
    std::deque<uint32_t> in;                                            // channel 29 gives these; when there are none, the program ends
    std::vector<uint32_t> out;                                          // what channel 28 got
    std::vector<uint32_t> stops, halts, wrong;
    std::function<void(SPUContext& ctx, uint32_t value)> transfer;      // a write to channel 21, which starts a transfer on the console
    bool go_on = false, waiting = false;                                // after a stop; an event waits until channel 2 acknowledges it

    uint32_t read(SPUContext& ctx, uint32_t channel) override {
        if (channel == RdInMbox && !in.empty()) { const uint32_t v = in.front(); in.pop_front(); return v; }
        ctx.leave = kEnded;
        return channel;
    }
    void write(SPUContext& ctx, uint32_t channel, uint32_t value) override {
        if (channel == WrOutMbox) out.push_back(value);
        if (channel == WrEventAck) waiting = false;
        if (channel == MfcCmd && transfer) transfer(ctx, value);
    }
    uint32_t count(SPUContext&, uint32_t) override { return 1; }
    void stop(SPUContext& ctx, uint32_t code) override { stops.push_back(code); if (!go_on) ctx.leave = kStopped; }
    void halt(SPUContext& ctx) override { halts.push_back(ctx.pc); ctx.leave = kHalted; }
    void illegal(SPUContext& ctx, uint32_t address, uint32_t word) override { wrong.push_back(address), wrong.push_back(word), ctx.leave = kEnded; }
    bool event_pending(SPUContext&) override { return waiting; }
};

struct Spu {
    alignas(128) uint8_t ls[kLocalStore] = {};
    SPUContext ctx;
    Machine machine;
    Spu() { reset(ctx, ls, machine, 0); }
    SPULeave run(uint32_t from) { ctx.pc = from; ctx.leave = kStay; return cell_spu::run(ctx); }
    SPULeave interpret(uint32_t from) { ctx.pc = from; ctx.leave = kStay; return cell_spu::interpret(ctx, ~0ull); }
    uint32_t word(int r, uint32_t n = 0) const { return spu_word(ctx.r[r], n); }
    // Something outside brings bytes, and says so.
    void bring(uint32_t address, const std::vector<uint8_t>& bytes) { std::memcpy(ls + address, bytes.data(), bytes.size()); code_written(ctx, address, uint32_t(bytes.size())); }
};
inline std::unique_ptr<Spu> make(const Assembler& a) { auto s = std::make_unique<Spu>(); a.place(s->ls); return s; }

// What two programs that did the same have in common.
inline bool same_end(const Spu& a, const Spu& b) {
    return std::memcmp(a.ctx.r, b.ctx.r, sizeof a.ctx.r) == 0 && std::memcmp(&a.ctx.fpscr, &b.ctx.fpscr, sizeof a.ctx.fpscr) == 0 && std::memcmp(a.ls, b.ls, kLocalStore) == 0 && a.ctx.pc == b.ctx.pc &&
           a.ctx.leave == b.ctx.leave && a.ctx.srr0 == b.ctx.srr0 && a.ctx.interrupts == b.ctx.interrupts && a.machine.out == b.machine.out && a.machine.stops == b.machine.stops;
}

// A recompiled image. It is never given back, as the registry keeps what it points to.
struct Recompiled {
    std::string name;
    std::vector<uint8_t> bytes;
    std::vector<SPUFuncMapping> functions;
    SPUImage image{};
};
inline Recompiled& recompiled(const char* name, const Assembler& a, std::vector<SPUFuncMapping> functions, bool relocatable = false) {
    Recompiled& r = *new Recompiled{name, a.bytes(), std::move(functions), {}};
    r.image = {kSpuCodeVersion, r.name.c_str(), relocatable, relocatable ? 0 : a.base(), uint32_t(r.bytes.size()), code_hash(r.bytes), r.bytes.data(), r.functions.data(), uint32_t(r.functions.size())};
    return r;
}
inline const SPUImage& add(const char* name, const Assembler& a, std::vector<SPUFuncMapping> functions, bool relocatable = false) {
    const SPUImage& image = recompiled(name, a, std::move(functions), relocatable).image;
    add_image(image);
    return image;
}

// The entry of missed() for the code that begins at `address`: instructions, 0 when there is none.
inline uint64_t missed_at(uint32_t address, uint32_t bytes = 0) {
    uint64_t all = 0;
    for (const Missed& m : missed()) if (m.address == address && (!bytes || m.bytes == bytes)) all += m.instructions;
    return all;
}
inline uint64_t missed_sum() {
    uint64_t all = 0;
    for (const Missed& m : missed()) all += m.instructions;
    return all;
}

}  // namespace nue::legacy::cell_spu::test
