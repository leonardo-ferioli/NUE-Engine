// The adapter as the expansion interface sees it: a command that names a register, then the bytes of it. The network is whatever `wire` is.
#pragma once
#include "broadband/chip.hpp"
#include "broadband/shim.hpp"
#include "nue_legacy/dol/system/expansion.hpp"

namespace nue::legacy::gamecube::bba {

class Adapter final : public dol::ExiDevice {
public:
    Adapter(dol::Clock& clock, Wire& wire, const uint8_t (&mac)[6], std::function<void()> interrupt_changed);
    void select() override;
    void deselect() override;
    uint8_t exchange(uint8_t out) override;
    bool interrupt() const override { return line_; }
    void look();                                             // the wire may have something
private:
    void tell();                                             // whoever waits for the interrupt, if it changed

    std::function<void()> interrupt_changed_;
    bool line_ = false;
    Shim shim_;
    Chip chip_;
    uint32_t command_ = 0, address_ = 0, count_ = 0, header_ = 0;                // `count_`: bytes since the device was selected; `header_`: how many of them say what is wanted
};

}  // namespace nue::legacy::gamecube::bba
