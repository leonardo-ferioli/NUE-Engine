// What the tests of the sound share: a sink that keeps what it gets, programs with a number of one's choice, and the processor's side of the DSP's registers.
#pragma once
#include "nue_legacy/dol/audio/audio.hpp"
#include "nue_legacy/dol/bridge/testing.hpp"
#include "nue_legacy/ppc/big_endian.hpp"

#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <span>
#include <vector>

namespace audio_test {
using namespace nue::legacy;
using namespace nue::legacy::dol;

struct RecordingSink final : SoundSink {
    std::vector<int16_t> mixed, disc;
    std::vector<uint32_t> mixed_rates, disc_rates;                  // of every call
    float left = -1, right = -1;
    void push(std::span<const int16_t> stereo, uint32_t rate) override {
        mixed.insert(mixed.end(), stereo.begin(), stereo.end());
        mixed_rates.push_back(rate);
    }
    void stream(std::span<const int16_t> stereo, uint32_t rate, float l, float r) override {
        disc.insert(disc.end(), stereo.begin(), stereo.end());
        disc_rates.push_back(rate);
        left = l;
        right = r;
    }
};

// 32 bytes that program_hash() gives this number: nobody's program, and known as one that a console has.
inline std::vector<uint8_t> forged(uint32_t hash) {
    std::vector<uint8_t> code(32);
    for (int i = 0; i < 4; ++i) code[size_t(i) * 8] = uint8_t(hash >> 8 * i);
    return code;
}
inline constexpr uint32_t kCardUnlock = 0x65D6CC6F, kCardUnlockWii = 0x65DA0C63, kGbaHandshake = 0xDD7E72D5;

inline void put(Memory& memory, uint32_t address, std::span<const uint8_t> bytes) { std::memcpy(memory.at(address, uint32_t(bytes.size())), bytes.data(), bytes.size()); }
inline void put_words(Memory& memory, uint32_t address, std::initializer_list<uint32_t> words) {
    for (const uint32_t word : words) { ppc::to_be<uint32_t>(memory.at(address, 4), word); address += 4; }
}
inline uint32_t word(Memory& memory, uint32_t address) { return ppc::from_be<uint32_t>(memory.at(address, 4)); }

// The registers as the SDK uses them.
struct Processor {
    Device& dsp;
    uint32_t read(uint32_t offset) { return dsp.read(offset, 2); }
    void write(uint32_t offset, uint32_t value) { dsp.write(offset, value, 2); }
    uint32_t control() { return read(0x0A); }
    void control(uint32_t value) { write(0x0A, value); }

    void send(uint32_t mail) { write(0, mail >> 16); write(2, mail & 0xFFFF); }
    bool sent() { return !(read(0) & 0x8000); }                     // the DSP has taken it
    bool has_mail() { return read(4) & 0x8000; }
    uint32_t receive() { const uint32_t high = read(4); return high << 16 | read(6); }

    // The interrupts: which are on now, and the acknowledgement of one.
    static constexpr uint32_t kDma = 1 << 3, kAram = 1 << 5, kMail = 1 << 7;
    static constexpr uint32_t kFlags = kDma | kAram | kMail, kAllMasks = kFlags << 1;
    bool raised(uint32_t flag) { return control() & flag; }
    void acknowledge(uint32_t flag) { control((control() & ~kFlags) | flag); }

    // DSPInit and the ROM: everything masked in, the DSP running, a program with the ROM's five pairs.
    uint32_t reset_and_run() {
        control(0x0801 | kFlags | 0x4);
        control(0x0800 | kAllMasks);
        return receive();
    }
    void boot(uint32_t address, uint32_t bytes, uint32_t start = 0x10) {
        for (const uint32_t mail : {0x80F3A001u, address, 0x80F3C002u, 0u, 0x80F3A002u, bytes, 0x80F3B002u, 0u, 0x80F3D001u, start}) send(mail);
    }
    void audio_ram_dma(uint32_t main, uint32_t aram, uint32_t bytes, bool to_main) {
        write(0x20, main >> 16); write(0x22, main & 0xFFFF);
        write(0x24, aram >> 16); write(0x26, aram & 0xFFFF);
        write(0x28, (to_main ? 0x8000u : 0u) | bytes >> 16); write(0x2A, bytes & 0xFFFF);
    }
    void play(uint32_t address, uint32_t bytes) {
        write(0x30, address >> 16); write(0x32, address & 0xFFFF);
        write(0x36, 0x8000 | bytes / 32);
    }
};

// A console with nothing but its sound.
struct Sound {
    explicit Sound(bool wii = false) : console(wii), dsp(DspInterface::create(console.machine, sink, !wii)), cpu{*dsp} {}
    TestMachine console;
    RecordingSink sink;
    std::unique_ptr<DspInterface> dsp;
    Processor cpu;
    bool line() const { return console.interrupts.is(Interrupt::Dsp); }
    uint32_t raised() const { return console.interrupts.raised[uint32_t(Interrupt::Dsp)]; }
};

}  // namespace audio_test
