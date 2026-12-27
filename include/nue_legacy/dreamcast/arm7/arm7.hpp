// The processor of the sound chip: an ARM7DI (ARMv3, 32-bit instructions only, little-endian), which runs a driver that the game uploads to sound memory. The driver is a file of the disc, so its code can be
// translated ahead of time, word by word: each instruction becomes a function with its address and its bits as constants (nue_dreamcast_arm7_compile). A word that nobody translated is interpreted or stops the
// program, as the port says.
//
//   Arm7 cpu(bus);
//   cpu.add(translated_driver);            optional
//   cpu.reset();                           when bit 0 of AICA register 0x2C00 falls
//   cpu.run(512);                          22.5792 MHz: 512 cycles for each sample of sound
#pragma once

#include <cstdint>
#include <vector>

namespace nue::legacy::dreamcast::arm7 {

// What the processor sees: sound memory at 0 (read directly), the chip's registers at 0x00800000.
class SoundBus {
public:
    virtual ~SoundBus() = default;
    virtual uint8_t* memory() = 0;                                 // 2 MiB, repeated below 0x00800000
    virtual uint32_t read(uint32_t address, unsigned bytes) = 0;   // registers only
    virtual void write(uint32_t address, uint32_t value, unsigned bytes) = 0;
};

struct State {
    uint32_t r[16] = {};                                           // the active bank; r[15] is the address of the instruction that runs + 8
    uint32_t cpsr = 0xD3;                                          // flags in bits 31-28, I 7, F 6, mode 4-0
    uint32_t spsr[6] = {};                                         // of FIQ, IRQ, SVC, ABT, UND by bank number; [0] unused
    uint32_t banked[6][7] = {};                                    // r8-r14 of the banks that are not active (r8-r12 differ in FIQ only)
    uint32_t next = 0;                                             // address of the next instruction
    int32_t cycles = 0;                                            // left in this run
    bool fiq = false;                                              // the line: every interrupt of the sound chip arrives there
    SoundBus* bus = nullptr;
};

// One instruction that was translated: does it, sets state.next, takes its cycles.
using Instruction = void (*)(State& state);
struct TranslatedWord { uint32_t word; Instruction run; };         // `word`: what must be in memory for it to be this one
struct Translated { const char* name; uint32_t address, count; const TranslatedWord* words; };

enum class Unknown : uint8_t { interpret, stop };                  // of a word that no translation covers

class Arm7 {
public:
    explicit Arm7(SoundBus& bus) { state_.bus = &bus; }
    void add(const Translated& code) { translated_.push_back(&code); }                 // must outlive this
    void set_unknown(Unknown what) { unknown_ = what; }
    void reset();                                                  // supervisor mode, interrupts off, address 0
    void set_fiq(bool up) { state_.fiq = up; }
    void run(int32_t cycles);                                      // what is over goes into the next run
    State& state() { return state_; }
    uint64_t interpreted() const { return interpreted_; }          // instructions that had no translation

private:
    State state_;
    std::vector<const Translated*> translated_;
    Unknown unknown_ = Unknown::interpret;
    uint64_t interpreted_ = 0;
};

}  // namespace nue::legacy::dreamcast::arm7
