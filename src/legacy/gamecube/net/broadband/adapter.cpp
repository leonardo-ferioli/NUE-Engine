#include "broadband/adapter.hpp"

#include <utility>

namespace nue::legacy::gamecube::bba {

Adapter::Adapter(dol::Clock& clock, Wire& wire, const uint8_t (&mac)[6], std::function<void()> interrupt_changed)
    : interrupt_changed_(std::move(interrupt_changed)), shim_(clock, [this] { tell(); }), chip_(clock, wire, mac, [this] { tell(); }) {}

void Adapter::tell() {
    const bool line = shim_.line(chip_.line());
    if (line == line_) return;
    line_ = line;
    if (interrupt_changed_) interrupt_changed_();
}

void Adapter::select() { command_ = address_ = count_ = header_ = 0; }
void Adapter::deselect() {
    chip_.look();                                            // the guest may have made room, or begun to receive
    tell();
    select();
}
void Adapter::look() {
    chip_.look();
    tell();
}

// Two bytes for a register of the adapter, four for one of the chip (the first bit says which); the second bit is set to write. Data follows until the device is
// deselected, one byte for each address.
uint8_t Adapter::exchange(uint8_t out) {
    if (!count_) header_ = out & 0x80 ? 4 : 2;
    if (count_ < header_) {
        command_ = command_ << 8 | out;
        if (++count_ == header_) address_ = header_ == 4 ? command_ >> 8 & 0xFFFF : command_ >> 8 & 0x3F;
        return 0;
    }
    const uint32_t index = count_++ - header_;
    const bool writes = command_ >> (header_ * 8 - 2) & 1;
    uint8_t in = 0;
    if (header_ == 2) {
        if (writes) shim_.write(address_, index, out);
        else in = shim_.read(address_, index, chip_.line());
    } else {
        if (writes) chip_.write(address_, out);
        else in = chip_.read(address_);
        address_ = Chip::next(address_);
    }
    if (writes) tell();
    return in;
}

}  // namespace nue::legacy::gamecube::bba
