// One instruction at a time: every opcode from 256 states, its registers and what the bus did in each machine cycle, against hashes from the model (golden.hpp). For opcode `op` and n = 0 to 255:
//   u, w              the first two outputs of splitmix64 seeded with op << 16 | n
//   bytes of u        A, F (without its low half), B, C, D, E, H, L
//   w                 SP, PC, first operand byte, second operand byte, IME (one bit)
//   memory            ((address ^ address >> 7) * A7 + n) & FF, apart from what was written; the instruction stands at PC
//   hashed            A, F, B, C, D, E, H, L, SP low and high, PC low and high, IME, "EI was run", then four bytes for each machine cycle
#include "nue_legacy/sm83/run.hpp"
#include "golden.hpp"
#include "nue_test.h"

#include <map>
#include <vector>

using namespace nue::legacy::sm83;

namespace {
uint64_t splitmix(uint64_t& state) {
    uint64_t z = state += 0x9E3779B97F4A7C15ull;
    z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ z >> 27) * 0x94D049BB133111EBull;
    return z ^ z >> 31;
}

struct Flat {
    unsigned n = 0;
    std::map<uint16_t, uint8_t> written;
    std::vector<uint8_t> log;
    uint8_t byte(uint16_t a) const { const auto i = written.find(a); return i != written.end() ? i->second : uint8_t((a ^ a >> 7) * 0xA7 + n); }
    void record(const Context& c, uint8_t kind, uint16_t a, uint8_t v) {
        const size_t at = size_t(c.now / c.mcycle) * 4;
        log.resize(at + 4);
        log[at] = kind;
        log[at + 1] = uint8_t(a);
        log[at + 2] = uint8_t(a >> 8);
        log[at + 3] = v;
    }
};
Flat& of(Context& c) { return *static_cast<Flat*>(c.bus.user); }

uint32_t opcode_hash(unsigned op) {
    uint64_t h = 0xCBF29CE484222325ull;
    const auto add = [&](unsigned v) { h = (h ^ uint8_t(v)) * 0x100000001B3ull; };
    for (unsigned n = 0; n < 256; ++n) {
        uint64_t state = uint64_t(op) << 16 | n;
        const uint64_t u = splitmix(state), w = splitmix(state);
        Flat flat;
        flat.n = n;
        Context c;
        c.bus.user = &flat;
        c.bus.read = [](Context& x, uint16_t a) -> uint8_t { const uint8_t v = of(x).byte(a); of(x).record(x, 1, a, v); return v; };
        c.bus.write = [](Context& x, uint16_t a, uint8_t v) { of(x).record(x, 2, a, v); of(x).written[a] = v; };
        c.a = uint8_t(u); c.f = uint8_t(u >> 8 & 0xF0); c.b = uint8_t(u >> 16); c.c = uint8_t(u >> 24); c.d = uint8_t(u >> 32); c.e = uint8_t(u >> 40); c.h = uint8_t(u >> 48); c.l = uint8_t(u >> 56);
        c.sp = uint16_t(w);
        c.pc = uint16_t(w >> 16);
        c.ime = uint8_t(w >> 48 & 1);
        const uint8_t code[3] = {uint8_t(op & 0x100 ? 0xCB : op), uint8_t(op & 0x100 ? op : w >> 32), uint8_t(w >> 40)};
        for (unsigned i = 0; i < (op & 0x100 ? 2u : 3u); ++i) flat.written[uint16_t(c.pc + i)] = code[i];
        step(c);
        for (unsigned v : {unsigned(c.a), unsigned(c.f), unsigned(c.b), unsigned(c.c), unsigned(c.d), unsigned(c.e), unsigned(c.h), unsigned(c.l)}) add(v);
        add(c.sp); add(c.sp >> 8u); add(c.pc); add(c.pc >> 8u); add(c.ime); add(c.ei_delay);
        flat.log.resize(size_t(c.now / c.mcycle) * 4);             // idle cycles at the end
        for (uint8_t v : flat.log) add(v);
    }
    return uint32_t(h ^ h >> 32);
}
}  // namespace

TEST_CASE(every_opcode) {
    unsigned checked = 0;
    for (unsigned op = 0; op < 512; ++op) {
        if (!test::kOpcodes[op]) continue;
        ++checked;
        const uint32_t h = opcode_hash(op);
        if (h != test::kOpcodes[op]) std::printf("  opcode %s%02X\n", op & 0x100 ? "CB " : "", op & 0xFF);
        CHECK_EQ(h, test::kOpcodes[op]);
    }
    CHECK_EQ(checked, 498u);
}

TEST_CASE(missing_opcodes_lock) {
    for (unsigned op : {0xD3u, 0xDBu, 0xDDu, 0xE3u, 0xE4u, 0xEBu, 0xECu, 0xEDu, 0xF4u, 0xFCu, 0xFDu}) {
        CHECK_EQ(test::kOpcodes[op], 0u);
        Flat flat;
        flat.written[0x100] = uint8_t(op);
        Context c;
        c.bus.user = &flat;
        c.bus.read = [](Context& x, uint16_t a) -> uint8_t { return of(x).byte(a); };
        c.pc = 0x100;
        step(c);
        CHECK_EQ(int(c.locked), 1);
    }
}

TEST_MAIN_BEGIN
RUN(every_opcode);
RUN(missing_opcodes_lock);
TEST_MAIN_END
