// Sending: a frame that the guest writes into the FIFO, or a chain of them in the packet memory.
#include "broadband/chip.hpp"

#include <algorithm>

namespace nue::legacy::gamecube::bba {

void Chip::to_fifo(uint8_t value) {
    if (fifo_.size() < kFifoBytes) { fifo_.push_back(value); return; }
    overrun_ = true;
    regs_[kIr] |= kFifoEi;
}
void Chip::clear_fifo() {
    fifo_.clear();
    count_ = 0;
    overrun_ = false;
}

void Chip::start_sending(uint8_t how) {
    from_memory_ = how & kSt0;                               // both bits mean the packet memory too
    if (from_memory_) {
        if (!fetch()) { regs_[kNcra] &= uint8_t(~(kSt0 | kSt1)); return; }           // no frame there belongs to the chip
    } else {
        frame_ = fifo_;
        if (regs_[kGca] & kCountEnable && count_ && count_ < frame_.size()) frame_.resize(count_);     // the guest wrote whole words and says where the frame ends
    }
    send_after_its_time();
}
void Chip::send_after_its_time() {
    sending_ = clock_.after(wire_ticks(frame_.size(), clock_.rate()), [this] {
        sending_ = 0;
        sent();
    });
}

// The frame at TRP, if the guest has given it away. It begins with a descriptor: 12 bits for the page of the one after it, 12 for its length, 8 for its state.
bool Chip::fetch() {
    uint32_t at = page(kTrp);
    if (!(memory(at, 3) & kOwn)) return false;
    const uint32_t length = std::min<uint32_t>(memory(at, 1) >> 4 | memory(at, 2) << 4, kFifoBytes);
    frame_.clear();
    for (uint32_t offset = 4; frame_.size() < length;) {
        frame_.push_back(memory(at, offset));
        if (++offset < kPage) continue;
        offset = 0;
        at = (at + 1) % kPages == page(kBp) % kPages ? page(kTlbp) : at + 1;
    }
    return true;
}

void Chip::sent() {
    const bool good = !overrun_ || from_memory_;
    if (good && frame_.size() >= 14) {                       // less is no frame: it has not even a type
        if (!(regs_[kNcra] & kLoopback)) wire_.transmit(frame_);
        else if (regs_[kNcra] & kSr && !store(frame_)) lose();
    }
    regs_[kLtps] = good ? 0 : kTerr | kUnderflow;
    regs_[kIr] |= good ? kTi : kTei;
    if (from_memory_) {
        const uint32_t at = page(kTrp);
        memory(at, 3) = 0;                                   // sent, without a collision, and the guest's again
        set(kTrp, memory(at, 0) | (memory(at, 1) & 0x0F) << 8);
        if (fetch()) send_after_its_time();
    } else {
        clear_fifo();
    }
    if (!sending_) regs_[kNcra] &= uint8_t(~(kSt0 | kSt1));
    look();
    changed_();
}

}  // namespace nue::legacy::gamecube::bba
