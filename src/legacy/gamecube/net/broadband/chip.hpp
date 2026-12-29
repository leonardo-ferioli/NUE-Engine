// The Ethernet chip of the Broadband Adapter: its registers, its packet memory of 4 KB, and the frames that go through them. The behaviour is that of the data sheet of
// the MX98728EC; what the adapter's own chip adds to it is not documented, and is plain storage here.
#pragma once
#include "broadband/registers.hpp"
#include "broadband/wire.hpp"
#include "nue_legacy/dol/bridge/bus.hpp"

#include <array>
#include <functional>
#include <vector>

namespace nue::legacy::gamecube::bba {

class Chip {
public:
    // `changed` is called when time has changed something: a frame is out, one has come, an interrupt is due.
    Chip(dol::Clock& clock, Wire& wire, const uint8_t (&mac)[6], std::function<void()> changed);
    ~Chip();
    Chip(const Chip&) = delete;
    Chip& operator=(const Chip&) = delete;

    // One byte. Addresses repeat every 8 KB: the registers, then the packet memory from its second page on, then all of it once more, with the first page.
    uint8_t read(uint32_t address);
    void write(uint32_t address, uint8_t value);
    static uint32_t next(uint32_t address);                  // where the byte after this one goes: a port stays where it is
    bool line() const { return regs_[kIr] & regs_[kImr]; }
    void look();                                             // a frame may wait on the wire, or there may be room for it now

private:
    uint16_t get(uint32_t reg) const { return uint16_t(regs_[reg] | regs_[reg + 1] << 8); }
    void set(uint32_t reg, uint32_t value) { regs_[reg] = uint8_t(value); regs_[reg + 1] = uint8_t(value >> 8); }
    uint32_t page(uint32_t reg) const { return get(reg) & 0xFFF; }
    uint8_t& memory(uint32_t page, uint32_t offset) { return memory_[(page % kPages) * kPage + offset]; }
    void stop(dol::Clock::Event& event);
    void load_address();
    void start_anew();
    // registers.cpp
    void control(uint8_t value);
    // ports.cpp
    uint8_t read_through(uint32_t pointer, uint32_t& offset);
    void write_through(uint8_t value);
    // transmit.cpp
    void to_fifo(uint8_t value);
    void clear_fifo();
    void start_sending(uint8_t how);
    bool fetch();
    void send_after_its_time();
    void sent();
    // receive.cpp
    uint32_t next_receive_page(uint32_t page) const;
    bool fits(size_t bytes) const;
    bool store(std::span<const uint8_t> frame);
    void lose();
    void arrive();
    void count_arrival();

    dol::Clock& clock_;
    Wire& wire_;
    std::function<void()> changed_;
    std::array<uint8_t, 6> mac_{};
    std::array<uint8_t, 256> regs_{};
    std::array<uint8_t, kPage * kPages> memory_{};
    uint32_t read_offset_ = 0, write_offset_ = 0, io_offset_ = 0;                // the byte counters of the ports

    std::vector<uint8_t> fifo_, frame_;                      // what the guest has written; what is on the cable
    uint16_t count_ = 0;                                     // of the guest, for a chip that is told to use it
    bool from_memory_ = false, overrun_ = false;
    uint32_t arrived_ = 0;                                   // frames since the last interrupt for one
    dol::Clock::Event sending_ = 0, arrival_ = 0, patience_ = 0;
};

}  // namespace nue::legacy::gamecube::bba
