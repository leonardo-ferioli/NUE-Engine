// The DSP as far as a game notices it: the ROM's loader, one program that is a model, and those that wait for their turn. The control register's part of it, too: reset,
// halt, and the way in without the ROM that the operating system takes for its stub.
#pragma once
#include "interface/loader.hpp"
#include "interface/mailbox.hpp"
#include "nue_legacy/dol/audio/audio.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::dol::audio {

class Core {
public:
    Core(Machine& machine, std::span<uint8_t> audio_ram, std::function<void()> interrupt);
    void add_programs(std::span<const MakeProgram> makers) { makers_.insert(makers_.end(), makers.begin(), makers.end()); }

    // ---- control register. reset() and load_stub() say with what the DSP begins; halt(false), which follows, lets it
    void reset(bool from_rom);                                      // the ROM, or what load_stub() brought
    void load_stub();                                               // 1 KiB from the middle of main memory
    void halt(bool on);
    void signal();
    bool halted() const { return halted_; }
    bool signal_waits() const { return signal_; }

    // ---- mailboxes
    Outbox& to_processor() { return outbox_; }
    uint16_t inbox_high() const { return uint16_t((inbox_ >> 16 & 0x7FFF) | (full_ ? 0x8000 : 0)); }
    uint16_t inbox_low() const { return uint16_t(inbox_); }
    void write_high(uint16_t value) { inbox_ = uint32_t(value) << 16 | (inbox_ & 0xFFFF); }
    void write_low(uint16_t value);                                 // sends it

private:
    struct Program {
        std::unique_ptr<DspProgram> model;
        uint32_t id = 0, address = 0, length = 0, start = 0;
    };
    void begin();
    void take();
    void receive(uint32_t mail);
    void enter_rom();
    void boot(uint32_t address, uint32_t length, uint32_t start);
    void make(std::span<const uint8_t> code);                       // the model for program_
    void change_programs();

    Machine& machine_;
    const std::span<uint8_t> audio_ram_;
    std::vector<MakeProgram> makers_;
    Outbox outbox_;
    uint32_t inbox_ = 0;
    bool full_ = false;                                             // the processor's mail was not taken yet
    bool halted_ = true, begun_ = false, signal_ = false;
    bool rom_ = true;                                               // the ROM runs; otherwise program_
    Loader loader_;
    std::vector<uint8_t> stub_;
    Program program_;
    std::vector<Program> resting_;
    uint32_t last_id_ = 0;
    bool asked_ = false;                                            // the program has said that others may run
    std::array<uint32_t, 10> change_{};
    uint32_t change_words_ = 0;                                     // of them still to come
};

}  // namespace nue::legacy::dol::audio
