// Every word from eight states made by chance, against a second model in Python (chip_model.py) that agrees with the 317,500 cases of SingleStepTests/m68000: registers, clocks, and every access with its address and its
// value, in order. chip_steps.inc has one number for every 64 words; for the first groups that differ this prints the number of each word, and `python chip_steps.py <word> <state>` tells the step in words.
#include "m68k_support.hpp"

#include <utility>

using namespace m68k_test;

namespace {

constexpr uint32_t kNumbers[1024] = {
#include "chip_steps.inc"
};

uint32_t mix(uint32_t z) {
    z = (z ^ z >> 16) * 0x85EBCA6Bu;
    z = (z ^ z >> 13) * 0xC2B2AE35u;
    return z ^ z >> 16;
}
struct Chance {
    uint32_t state;
    uint32_t next() { return mix(state += 0x9E3779B9u); }
};

uint32_t value(Chance& chance) {
    const uint32_t number_ = chance.next(), sort = chance.next() & 7;
    switch (sort) {
    case 0: return number_ & 0xFF;
    case 1: return number_ & 0x1F;
    case 2: return 0;
    case 3: return number_ | 0xFFFFFF00u;
    default: return number_;
    }
}

// Every word of the memory is a number computed from its address, until something else is written there.
struct Computed : Bus {
    uint32_t key = 0;
    std::vector<std::pair<uint32_t, uint16_t>> written;
    std::vector<uint32_t> log;

    uint16_t word(uint32_t address) const {
        for (auto w = written.rbegin(); w != written.rend(); ++w) if (w->first == address) return w->second;
        const uint32_t number_ = mix((address ^ key) * 0x9E3779B1u) & 0xFFFF;
        return uint16_t(address < 0x400 && address & 2 ? number_ & ~1u : number_);
    }
    uint32_t note(bool writes, uint32_t address, unsigned bytes, uint32_t number_) {
        log.push_back(uint32_t(writes) << 31 | bytes << 24 | address);
        log.push_back(number_);
        return number_;
    }
    uint8_t read8(uint32_t address) override { return uint8_t(note(false, address, 1, address & 1 ? word(address & ~1u) & 0xFFu : unsigned(word(address)) >> 8)); }
    uint16_t read16(uint32_t address) override { return uint16_t(note(false, address, 2, word(address))); }
    void write8(uint32_t address, uint8_t number_) override {
        note(true, address, 1, number_);
        const unsigned was = word(address & ~1u);
        written.emplace_back(address & ~1u, uint16_t(address & 1 ? (was & 0xFF00) | number_ : (was & 0xFF) | unsigned(number_) << 8));
    }
    void write16(uint32_t address, uint16_t number_) override {
        note(true, address, 2, number_);
        written.emplace_back(address, number_);
    }
};

struct Steps {
    Computed memory;
    M68000 cpu{memory};

    uint32_t one(unsigned word, unsigned state) {
        Chance chance{word << 8 | state};
        memory.key = chance.next();
        Registers r;
        for (uint32_t& d_ : r.d) d_ = value(chance);
        for (int i = 0; i < 7; ++i) {
            const uint32_t number_ = value(chance);
            r.a[i] = chance.next() & 3 ? number_ & ~1u : number_;
        }
        r.a[7] = chance.next() & ~1u;
        const uint32_t other = chance.next() & ~1u;
        r.pc = chance.next() & ~1u;
        r.sr = uint16_t(chance.next() & 0xA71F);
        if (chance.next() & 1) r.sr |= 0x2000;
        r.usp = r.ssp = other;                                      // the one in use is a[7]
        memory.written.clear();
        memory.log.clear();
        memory.written.emplace_back(r.pc & 0xFFFFFF, uint16_t(word));
        cpu.set_registers(r);
        const int clocks = cpu.run(1);
        r = cpu.registers();
        uint32_t number_ = 0x811C9DC5u;
        const auto add = [&](uint32_t item) {
            number_ = (number_ ^ item) * 0x01000193u;
            number_ ^= number_ >> 15;
        };
        for (uint32_t d_ : r.d) add(d_);
        for (uint32_t a_ : r.a) add(a_);
        for (uint32_t item : {r.pc, uint32_t(r.sr), r.usp, r.ssp, uint32_t(clocks), uint32_t(cpu.state())}) add(item);
        for (uint32_t item : memory.log) add(item);
        return number_;
    }
};

TEST_CASE(every_word_from_eight_states) {
    Steps steps;
    int told = 0;
    for (unsigned group = 0; group < 1024; ++group) {
        uint32_t numbers[64], whole = 0;
        for (unsigned i = 0; i < 64; ++i) {
            uint32_t number_ = 0;
            for (unsigned state = 0; state < 8; ++state) number_ = mix(number_ ^ steps.one(group * 64 + i, state));
            numbers[i] = number_;
            whole = mix(whole ^ number_);
        }
        ++nue_test::checks();
        if (whole == kNumbers[group]) continue;
        ++nue_test::failures();
        if (++told > 12) continue;
        std::printf("  FAIL the words from %04X on:", group * 64);
        for (unsigned i = 0; i < 64; ++i) std::printf("%s%08X", i % 16 ? " " : "\n    ", unsigned(numbers[i]));
        std::printf("\n");
    }
    CHECK_EQ(told, 0);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(every_word_from_eight_states);
TEST_MAIN_END
