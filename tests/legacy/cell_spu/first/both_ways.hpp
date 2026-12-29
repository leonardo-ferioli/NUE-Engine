// The same program twice, recompiled and interpreted, and a comparison of all that can be seen of it: registers, local store, and everything it asked the machine around it,
// with the registers of that moment.
#pragma once
#include "decode/spu_isa.hpp"
#include "nue_legacy/cell_spu/runtime.hpp"
#include "nue_test.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::cell_spu::test {

struct Asked {
    char what;                                      // r read, w write, c count, s stop, h halt, i illegal
    uint32_t number, value, pc;                     // of the channel; `pc` is where the program goes on. 0 for a count, which does not say
    uint64_t registers;                             // a hash of all of them
    bool operator==(const Asked&) const = default;
};
inline uint64_t hash_of(const void* from, size_t bytes) { return code_hash({static_cast<const uint8_t*>(from), bytes}); }

struct Console : SPUHost {
    std::vector<Asked> asked;
    std::function<uint32_t(SPUContext& ctx, uint32_t channel)> answer;              // rdch; without it the program ends there
    std::function<void(SPUContext& ctx, uint32_t channel, uint32_t value)> take;    // wrch
    uint32_t go_on_below = 0;                       // after a stop with a smaller code the program goes on
    bool waiting = false;                           // an event, until channel 2 acknowledges it. That is also what rchcnt says of channel 0

    void note(const SPUContext& ctx, char what, uint32_t number, uint32_t value) { asked.push_back({what, number, value, ctx.pc, hash_of(ctx.r, sizeof ctx.r)}); }
    uint32_t read(SPUContext& ctx, uint32_t channel) override {
        note(ctx, 'r', channel, 0);
        if (answer) return answer(ctx, channel);
        ctx.leave = kEnded;
        return 0;
    }
    void write(SPUContext& ctx, uint32_t channel, uint32_t value) override {
        note(ctx, 'w', channel, value);
        if (channel == WrEventAck) waiting = false;
        if (take) take(ctx, channel, value);
    }
    uint32_t count(SPUContext&, uint32_t channel) override {
        asked.push_back({'c', channel, 0, 0, 0});
        return channel == RdEventStat ? waiting : 1;
    }
    void stop(SPUContext& ctx, uint32_t code) override {
        note(ctx, 's', code, 0);
        if (code >= go_on_below) ctx.leave = kStopped;
    }
    void halt(SPUContext& ctx) override { note(ctx, 'h', 0, 0); }                   // and says nothing: the SPU halts by itself
    void illegal(SPUContext& ctx, uint32_t address, uint32_t word) override { note(ctx, 'i', address, word), ctx.leave = kEnded; }
    bool event_pending(SPUContext&) override { return waiting; }

    std::vector<uint32_t> written(uint32_t channel) const {
        std::vector<uint32_t> all;
        for (const Asked& a : asked) if (a.what == 'w' && a.number == channel) all.push_back(a.value);
        return all;
    }
};

inline std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text.empty()) std::printf("there is nothing in %s\n", path.c_str());
    return {text.begin(), text.end()};
}
// What the console does with a program file.
inline uint32_t load_elf(uint8_t* ls, const std::vector<uint8_t>& file) {
    SPUElf elf;
    if (!read_elf(file, elf)) return std::printf("no program file\n"), 0;
    for (const SPUSegment& s : elf.segments) {
        if (s.type == 1) std::memcpy(ls + s.address, file.data() + s.offset, s.size);
        if (s.type == 2) std::memset(ls + s.address, int(s.fill), s.size);
    }
    return elf.entry;
}

struct Side {
    alignas(128) uint8_t ls[kLocalStore] = {};
    SPUContext ctx;
    Console console;
    bool translated;

    Side(bool recompiled, const std::vector<uint8_t>& file) : translated(recompiled) {
        reset(ctx, ls, console, file.empty() ? 0 : load_elf(ls, file));
        spu_preferred(ctx.r[1], 0x3FFE0);           // the stack, where the code at the beginning of a program puts it. At 0 the first frame would lie in the code
    }
    SPULeave go() {                                 // from ctx.pc on
        ctx.leave = kStay;
        set_interpreter_only(!translated);
        const SPULeave how = run(ctx);
        set_interpreter_only(false);
        return how;
    }
    uint32_t word(uint32_t r, uint32_t n = 0) const { return spu_word(ctx.r[r], n); }
    uint32_t memory(uint32_t address) const { return uint32_t(ls[address]) << 24 | uint32_t(ls[address + 1]) << 16 | uint32_t(ls[address + 2]) << 8 | ls[address + 3]; }
};

// Says what is not the same, the first of each kind.
inline bool same(const Side& a, const Side& b, const char* what = "", bool fpscr = true) {
    bool good = true;
    const auto differs = [&](const char* where, long long x, long long y) {
        std::printf("  %s: %s: %llx recompiled, %llx interpreted\n", what, where, x, y);
        good = false;
    };
    for (uint32_t r = 0; r < 128; ++r) {
        if (std::memcmp(&a.ctx.r[r], &b.ctx.r[r], 16) == 0) continue;
        std::printf("  %s: $%u: %08x %08x %08x %08x recompiled, %08x %08x %08x %08x interpreted\n", what, r, a.word(r), a.word(r, 1), a.word(r, 2), a.word(r, 3), b.word(r), b.word(r, 1), b.word(r, 2),
                    b.word(r, 3));
        good = false;
        break;
    }
    if (fpscr && std::memcmp(&a.ctx.fpscr, &b.ctx.fpscr, 16)) differs("fpscr", a.ctx.fpscr.u32[3], b.ctx.fpscr.u32[3]);
    if (a.ctx.pc != b.ctx.pc) differs("pc", a.ctx.pc, b.ctx.pc);
    if (a.ctx.leave != b.ctx.leave) differs("leave", a.ctx.leave, b.ctx.leave);
    if (a.ctx.srr0 != b.ctx.srr0) differs("srr0", a.ctx.srr0, b.ctx.srr0);
    if (a.ctx.interrupts != b.ctx.interrupts) differs("interrupts", a.ctx.interrupts, b.ctx.interrupts);
    for (uint32_t at = 0; at < kLocalStore; ++at) {
        if (a.ls[at] == b.ls[at]) continue;
        std::printf("  %s: the local store at %05x: %02x recompiled, %02x interpreted\n", what, at, a.ls[at], b.ls[at]);
        good = false;
        break;
    }
    const std::vector<Asked>&x = a.console.asked, &y = b.console.asked;
    for (size_t n = 0; n < x.size() || n < y.size(); ++n) {
        if (n < x.size() && n < y.size() && x[n] == y[n]) continue;
        for (const auto* side : {&x, &y}) {
            if (n < side->size()) std::printf("  %s: call %zu of the host %s: %c %u %x, pc %05x, registers %016llx\n", what, n, side == &x ? "recompiled" : "interpreted", (*side)[n].what, (*side)[n].number,
                                              (*side)[n].value, (*side)[n].pc, static_cast<unsigned long long>((*side)[n].registers));
            else std::printf("  %s: call %zu of the host %s: none\n", what, n, side == &x ? "recompiled" : "interpreted");
        }
        good = false;
        break;
    }
    return good;
}

// Instructions that run() interpreted although it should have had code for them.
inline uint64_t missed_sum() {
    uint64_t all = 0;
    for (const Missed& m : missed()) all += m.instructions;
    return all;
}
inline void say_missed() {
    for (const Missed& m : missed()) std::printf("  not recompiled: %05x, %u bytes, %llu instructions\n", m.address, m.bytes, static_cast<unsigned long long>(m.instructions));
}

}  // namespace nue::legacy::cell_spu::test
