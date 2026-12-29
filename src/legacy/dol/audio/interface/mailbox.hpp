// The mailbox from the DSP to the processor: one mail of 31 bits, and a bit that says that it is there. A program on the console waits until the box is empty before it sends
// the next one; here the mails wait instead of the program, each with the interrupt that belongs to it.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <utility>

namespace nue::legacy::dol::audio {

class Outbox {
public:
    explicit Outbox(std::function<void()> interrupt) : interrupt_(std::move(interrupt)) {}

    // ---- the DSP
    void send(uint32_t mail) { waiting_.push_back({mail, false}); deliver(); }
    void interrupt() {                                              // for the mail sent last: with a mail nobody can read yet the SDK's handler would wait inside the interrupt
        if (waiting_.empty()) interrupt_();
        else waiting_.back().interrupt = true;
    }
    void set_running(bool on) { running_ = on; deliver(); }         // a halted DSP sends nothing. What is in the box stays readable
    void clear() { waiting_.clear(); box_ &= ~kFull; }

    // ---- the processor: the upper half first, then the lower one, which empties the box
    uint16_t high() const { return uint16_t(box_ >> 16); }
    uint16_t take_low() {
        const uint16_t low = uint16_t(box_);
        box_ &= ~kFull;
        deliver();
        return low;
    }

private:
    static constexpr uint32_t kFull = 0x80000000;
    struct Mail { uint32_t value; bool interrupt; };
    void deliver() {
        if (!running_ || box_ & kFull || waiting_.empty()) return;
        const Mail mail = waiting_.front();
        waiting_.pop_front();
        box_ = mail.value | kFull;
        if (mail.interrupt) interrupt_();
    }
    const std::function<void()> interrupt_;
    std::deque<Mail> waiting_;
    uint32_t box_ = 0;
    bool running_ = false;
};

}  // namespace nue::legacy::dol::audio
