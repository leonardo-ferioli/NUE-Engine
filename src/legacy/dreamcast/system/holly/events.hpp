// What has happened (SB_ISTNRM, SB_ISTEXT, SB_ISTERR), what the program wants to be interrupted for (three masks for each of three levels), and what the processor is told.
#pragma once

#include "nue_legacy/sh/interrupts.hpp"
#include "transfer.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

class Events {
public:
    explicit Events(Wiring& wiring) : wiring_(wiring) {}
    void reset() { told_ = 0; }

    void raise(unsigned line);
    void lower(unsigned line);
    sh::Interrupt pending() const;

    uint32_t happened() const;                                     // SB_ISTNRM as the program reads it
    void acknowledge(uint32_t address, uint32_t bits);             // a write to one of the three

private:
    Wiring& wiring_;
    uint32_t told_ = 0;                                            // errors that the log has
};

}  // namespace nue::legacy::dreamcast::system::holly
