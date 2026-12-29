// The registers of the chip as the guest reads and writes them.
#include "broadband/chip.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::bba {
namespace {
constexpr bool within(uint32_t address, uint32_t reg, uint32_t bytes) { return address - reg < bytes; }
}  // namespace

Chip::Chip(dol::Clock& clock, Wire& wire, const uint8_t (&mac)[6], std::function<void()> changed) : clock_(clock), wire_(wire), changed_(std::move(changed)) {
    std::copy(std::begin(mac), std::end(mac), mac_.begin());
    regs_[kNcrb] = kPr;
    regs_[kAnalog] = 0x07;
    regs_[kNwayc] = 0x84;
    regs_[kMisc1] = 0x3C;
    regs_[kPhyMode] = regs_[kPhyPeer] = 0x1F;                // both sides can do everything, so no driver finds it worth agreeing again
    load_address();
}
Chip::~Chip() {
    stop(sending_);
    stop(arrival_);
    stop(patience_);
}

void Chip::stop(dol::Clock::Event& event) {
    if (event) clock_.cancel(event);
    event = 0;
}
void Chip::load_address() { std::copy(mac_.begin(), mac_.end(), regs_.begin() + kPar); }

// The software's reset: what the data sheet marks with an asterisk. The page pointers, the interrupt mask and the address stay.
void Chip::start_anew() {
    stop(sending_);
    stop(arrival_);
    stop(patience_);
    clear_fifo();
    from_memory_ = false;
    arrived_ = 0;
    for (const uint32_t r : {uint32_t(kTrb), uint32_t(kLtps), uint32_t(kLrps), uint32_t(kMpc), uint32_t(kMpc) + 1, uint32_t(kIr), uint32_t(kEeprom), uint32_t(kBict)}) regs_[r] = 0;
    regs_[kNcra] = kReset;                                   // until the guest writes it as 0
    regs_[kNcrb] = kPr;
    read_offset_ = write_offset_ = io_offset_ = 0;
    wire_.reset();
}

uint32_t Chip::next(uint32_t address) {
    const uint32_t a = address % kWindow;
    return within(a, kTwd, 4) || within(a, kRrd, 4) || within(a, kWrTxFifo, 8) ? address : address + 1;
}

uint8_t Chip::read(uint32_t address) {
    const uint32_t a = address % kWindow;
    if (a >= kPage) return memory_[a % memory_.size()];
    if (within(a, kRrd, 4)) return read_through(kRrp, read_offset_);
    if (within(a, kIord, 4)) return read_through(kIordp, io_offset_);
    if (within(a, kTwd, 4) || within(a, kWrTxFifo, 4)) return 0;             // only to write
    switch (a) {
    case kTxFifoCount: return uint8_t(fifo_.size());
    case kTxFifoCount + 1: return uint8_t(fifo_.size() >> 8);
    case kNwayc: return regs_[a] & 0x04 ? uint8_t((regs_[a] & ~0x38) | 0x28) : regs_[a];           // agreed, link good
    case kNways: return 0x1E;                                                                    // 100 Mbit/s, the other side agrees by itself, done, both ways at once
    case kLpc: return 0x4F;                                                                      // which it said with this word
    case kHipr: return page(kRwp) == page(kRrp) ? 0x04 : 0x00;                                    // the ports never keep anybody waiting
    case kDmasr: return sending_ ? 0x20 : 0x10;
    case kId1: return 'X';
    case kId1 + 1: return 'M';
    case kId2: return 1;
    case kId2 + 1: return 0;
    default: return regs_[a];
    }
}

void Chip::write(uint32_t address, uint8_t value) {
    const uint32_t a = address % kWindow;
    if (a >= kPage) { memory_[a % memory_.size()] = value; return; }
    if (within(a, kWrTxFifo, 4)) return to_fifo(value);
    if (within(a, kTwd, 4)) return write_through(value);
    if (within(a, kRrd, 4) || within(a, kIord, 4) || within(a, kId1, 4)) return;                   // only to read
    switch (a) {
    case kLtps: case kLrps: case kNways: case kLpc: case kDmasr: case kHipr: return;               // so are these
    case kNcra: return control(value);
    case kIr: regs_[kIr] &= uint8_t(~value); return;
    case kTxFifoCount: count_ = uint16_t((count_ & 0xF00) | value); return;
    case kTxFifoCount + 1: count_ = uint16_t((count_ & 0xFF) | (value & 0x0F) << 8); return;
    case kMisc1: if (value & kTxFifoReset) clear_fifo(); break;
    case kEeprom: if (value & kEeld) load_address(); break;                                       // and the bit stays: done
    // A page pointer that is written begins at the start of its page.
    case kRrp: case kRrp + 1: read_offset_ = 0; break;
    case kTwp: case kTwp + 1: write_offset_ = 0; break;
    case kIordp: case kIordp + 1: io_offset_ = 0; break;
    default: break;
    }
    regs_[a] = value;
}

void Chip::control(uint8_t value) {
    if (value & kReset) return start_anew();
    constexpr uint8_t kStart = kSt0 | kSt1;
    if (sending_) {                                          // the two bits say what goes on, and no command is heard until it is over
        regs_[kNcra] = uint8_t((value & ~kStart) | (regs_[kNcra] & kStart));
        return;
    }
    regs_[kNcra] = value;
    if (value & kStart) start_sending(value & kStart);
}

}  // namespace nue::legacy::gamecube::bba
