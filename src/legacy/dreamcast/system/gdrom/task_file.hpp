// The registers of the drive: those of an ATA device that takes packets. A command is written, twelve bytes of a packet follow through the data register, and then bytes go one way or the other: through the same
// register, a piece at a time with an interrupt for each, or by a transfer of the console's bus (dma_read). Research: dreamcast.md 5.6.
#pragma once

#include "packets.hpp"
#include "unit.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::dreamcast::system::gdrom {

class TaskFile {
public:
    explicit TaskFile(Unit& unit);
    ~TaskFile();
    TaskFile(const TaskFile&) = delete;
    TaskFile& operator=(const TaskFile&) = delete;

    void reset();
    uint32_t read(uint32_t offset, unsigned bytes);                // offsets from 0x005F7000
    void write(uint32_t offset, uint32_t value, unsigned bytes);
    uint32_t dma_read(uint8_t* out, uint32_t bytes);

private:
    enum class Phase : uint8_t { idle, packet, gives, takes, waits, transfer, ending };
    enum : uint8_t { kCheck = 0x01, kDataRequest = 0x08, kSeekDone = 0x10, kReady = 0x40, kBusy = 0x80 };                 // status
    enum : uint8_t { kIsCommand = 0x01, kToHost = 0x02 };                                       // interrupt reason
    enum : uint8_t { kAborted = 0x04 };                                                         // error, with the sense key in the high half

    void signature();                                              // as after a reset, so that a program recognises a device with packets
    void command(uint8_t code);
    void packet();                                                 // twelve bytes are there
    void drop();                                                   // whatever goes on is over
    void end_read();
    void raise();
    void finish(Sense s);
    void finish_soon(Sense s);                                     // from an event, a cycle later
    void offer();                                                  // the next piece of bytes_ through the data register
    void prepare();                                                // the next sectors for it
    void happens(uint64_t when);
    uint16_t data_out();
    void data_in(uint16_t value);
    uint32_t in_a_piece() const { return limit_ ? limit_ : 0xF800; }
    void unknown(uint32_t offset, bool write);

    Unit& unit_;
    Packets packets_;
    machine::Event event_;
    Phase phase_ = Phase::idle;
    uint8_t status_ = 0, error_ = 0, features_ = 0, reason_ = 0, select_ = 0, control_ = 0;
    uint16_t count_ = 0;                                           // byte count
    bool counted_ = false;                                         // the program wrote it for the next command
    uint32_t limit_ = 0;                                           // its limit for a piece, 0: none
    std::vector<uint8_t> bytes_;                                   // that go one way or the other
    size_t at_ = 0;
    uint32_t piece_ = 0;                                           // left of the piece that the program is reading
    bool reading_ = false;                                         // sectors, and not an answer
    uint32_t fad_ = 0, left_ = 0;                                  // those that were not read yet
    Form form_;
    Sense ending_;
    bool complained_[2] = {};
};

}  // namespace nue::legacy::dreamcast::system::gdrom
