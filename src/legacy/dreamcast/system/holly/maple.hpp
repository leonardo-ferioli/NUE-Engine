// The way to the controllers. The program writes a list of frames into memory; Holly sends one after the other over the wires, puts each answer where its frame said, and tells when the list is over. The list is
// started by the program, or at the end of every vertical blank.
#pragma once

#include "transfer.hpp"

#include <array>
#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

class Maple {
public:
    explicit Maple(Wiring& wiring);
    ~Maple();
    Maple(const Maple&) = delete;
    Maple& operator=(const Maple&) = delete;
    void reset();

    void enable(uint32_t value);                                   // SB_MDEN
    void start(uint32_t value);                                    // SB_MDST
    void allow_again(uint32_t value);                              // SB_MSHTCL
    void blank_over();

private:
    void begin();
    void step(uint64_t when);
    bool entry(uint64_t& time);                                    // false: the list went wrong, and is over
    void answer();
    void finish();
    bool fail();                                                   // false, for entry()
    void give_back_the_bus();
    uint32_t word(uint32_t address);
    uint64_t sending(uint32_t bytes) const;

    Wiring& wiring_;
    machine::Event event_;
    bool running_ = false, last_ = false, waits_for_blank_ = false;
    bool used_up_ = false;                                         // SB_MSYS bit 12: one start by the blank, and no other before the program allows it
    uint8_t guns_ = 0;                                             // ports whose wires a light gun has
    uint32_t at_ = 0;                                              // the next word of the list
    uint32_t to_ = 0, words_ = 0;                                  // the answer that is on its way
    std::array<uint32_t, 256> reply_{};
};

}  // namespace nue::legacy::dreamcast::system::holly
