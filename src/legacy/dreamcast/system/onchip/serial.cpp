#include "serial.hpp"

#include "nue/core.h"

#include <cstdio>

namespace nue::legacy::dreamcast::system::onchip {

namespace {

constexpr size_t kQueue = 16;
constexpr uint32_t kSevenBits = 1u << 6, kParity = 1u << 5, kTwoStops = 1u << 3;                          // SCSMR2
constexpr uint32_t kSendInterrupt = 1u << 7, kReceiveInterrupt = 1u << 6, kSendOn = 1u << 5, kReceiveOn = 1u << 4, kErrorInterrupt = 1u << 3, kOutsideClock = 1u << 1;                    // SCSCR2
constexpr uint32_t kDataReady = 1u << 0, kReceiveFull = 1u << 1, kBreak = 1u << 4, kSendEmpty = 1u << 5, kSendEnd = 1u << 6, kError = 1u << 7;                                         // SCFSR2
constexpr uint32_t kLoop = 1u << 0, kEmptyIn = 1u << 1, kEmptyOut = 1u << 2, kFlowControl = 1u << 3;                      // SCFCR2
constexpr uint32_t kDataLevel = 1u << 0, kDataDriven = 1u << 1, kClearLevel = 1u << 4, kClearDriven = 1u << 5, kRequestLevel = 1u << 6, kRequestDriven = 1u << 7;                      // SCSPTR2
constexpr uint32_t kLost = 1u << 0;                                // SCLSR2
constexpr unsigned kQuietBits = 15;                                // after so long without a byte the program shall fetch what there is, few as they are
constexpr size_t kRoomBehind = 1;                                  // with flow control the other end is told to stop when only so many places are left

}  // namespace

Serial::Serial(Wiring& wiring) : Block(wiring), byte_over_([this](uint64_t when) { sent(when); }), quiet_([this](uint64_t) { settle(); }) {}
Serial::~Serial() {
    clock().cancel(byte_over_);
    clock().cancel(quiet_);
    end_line();
}

void Serial::reset() {
    clock().cancel(byte_over_);
    out_.clear();
    in_.clear();
    wire_ = Wire::idle;
    seen_ = 0;
    end_line();
    settle();
}

void Serial::connect(machine::SerialEnd* other) {
    if (other) end_line();
    other_ = other;
}

// ---------------------------------------------------------------------------------------------------- time
uint64_t Serial::bit_ticks() const { return (kPeripheral * 32 * (uint64_t(registers()[kScbrr2]) + 1)) << 2 * (registers()[kScsmr2] & 3); }
uint64_t Serial::byte_ticks() const {
    const uint32_t mode = registers()[kScsmr2];
    return bit_ticks() * (1 + (mode & kSevenBits ? 7 : 8) + (mode & kParity ? 1 : 0) + (mode & kTwoStops ? 2 : 1));                     // one bit begins it
}

uint32_t Serial::send_mark() const { return 8u >> (registers()[kScfcr2] >> 4 & 3); }
uint32_t Serial::receive_mark() const {
    constexpr uint8_t kMarks[4] = {1, 4, 8, 14};
    return kMarks[registers()[kScfcr2] >> 6 & 3];
}

// ---------------------------------------------------------------------------------------------------- out
void Serial::send(uint64_t from) {
    if (wire_ == Wire::busy || out_.empty() || !(registers()[kScscr2] & kSendOn)) return;
    const uint32_t control = registers()[kScfcr2];
    if ((control & kFlowControl) && !(control & kLoop) && other_ && !other_->ready()) {
        if (wire_ == Wire::held && byte_over_.armed()) return;
        wire_ = Wire::held;
        clock().at(byte_over_, from + byte_ticks());
        return;
    }
    shifting_ = out_.front();
    out_.pop_front();
    wire_ = Wire::busy;
    clock().at(byte_over_, from + byte_ticks());
}

void Serial::sent(uint64_t when) {
    const bool gone = wire_ == Wire::busy;
    wire_ = Wire::idle;
    if (gone) {
        if (registers()[kScfcr2] & kLoop) put(shifting_);
        else if (other_) other_->receive(shifting_);
        else print(shifting_);
    }
    send(when);
    settle();
}

// ---------------------------------------------------------------------------------------------------- in
void Serial::receive(uint8_t value) {
    if (registers()[kScfcr2] & kLoop) return;                      // the port listens to itself
    put(value);
}

void Serial::put(uint8_t value) {
    Registers& r = registers();
    if (!(r[kScscr2] & kReceiveOn) || (r[kScfcr2] & kEmptyIn)) return;
    if (in_.size() >= kQueue || (r[kSclsr2] & kLost)) {            // after the first byte that is lost nothing is received until the program clears the flag
        r[kSclsr2] |= kLost;
        r.refused(kSclsr2, 0, "a byte came when the queue was full: it is lost. The program sees it in ORER");
    } else {
        in_.push_back(r[kScsmr2] & kSevenBits ? value & 0x7F : value);
        last_received_ = wiring_.now();
    }
    settle();
}

bool Serial::ready() {
    const uint32_t pins = registers()[kScsptr2];
    if (!(registers()[kScscr2] & kReceiveOn)) return false;
    if (registers()[kScfcr2] & kFlowControl) return in_.size() < kQueue - kRoomBehind;
    if (pins & kRequestDriven) return !(pins & kRequestLevel);     // the program moves the wire by itself. Low: come
    return in_.size() < kQueue;
}

// ---------------------------------------------------------------------------------------------------- flags
void Serial::settle() {
    Registers& r = registers();
    uint32_t& flags = r[kScfsr2];
    if (out_.size() <= send_mark()) flags |= kSendEmpty;
    if (!(r[kScscr2] & kSendOn) || (wire_ != Wire::busy && out_.empty())) flags |= kSendEnd;
    if (in_.size() >= receive_mark()) flags |= kReceiveFull;
    clock().cancel(quiet_);
    if (!in_.empty() && in_.size() < receive_mark() && !(flags & kDataReady)) {
        const uint64_t when = last_received_ + kQuietBits * bit_ticks();
        if (wiring_.now() >= when) flags |= kDataReady;
        else clock().at(quiet_, when);
    }
    const uint32_t on = r[kScscr2];
    const bool errors = on & (kReceiveInterrupt | kErrorInterrupt);
    wiring_.line(kSerialReceive, (on & kReceiveInterrupt) && (flags & (kReceiveFull | kDataReady)));
    wiring_.line(kSerialSend, (on & kSendInterrupt) && (flags & kSendEmpty));
    wiring_.line(kSerialError, errors && (flags & kError));
    wiring_.line(kSerialBreak, errors && ((flags & kBreak) || (r[kSclsr2] & kLost)));
    if (asks && (wants_byte() || has_byte())) asks();
}

bool Serial::wants_byte() const { return (registers()[kScscr2] & kSendOn) && (registers()[kScfsr2] & kSendEmpty) && out_.size() < kQueue; }
bool Serial::has_byte() const { return (registers()[kScfsr2] & kReceiveFull) && !in_.empty(); }
void Serial::served(bool taken) {
    registers()[kScfsr2] &= taken ? ~(kReceiveFull | kDataReady) : ~(kSendEmpty | kSendEnd);
    settle();
}

// ---------------------------------------------------------------------------------------------------- the program
uint32_t Serial::look(uint32_t address, bool taken) {
    Registers& r = registers();
    switch (address) {
        case kScftdr2: return 0;
        case kScfrdr2: {
            const uint32_t value = in_.empty() ? r[kScfrdr2] : in_.front();
            if (!taken || in_.empty()) return value;
            r[kScfrdr2] = value;                                   // an empty queue shows the last one again
            in_.pop_front();
            settle();
            return value;
        }
        case kScfsr2:
            if (taken) seen_ |= r[kScfsr2];
            return r[kScfsr2];
        case kScfdr2: return uint32_t(out_.size()) << 8 | uint32_t(in_.size());
        case kScsptr2: {
            // Wires that the program does not drive show what is on them. A wire where nothing happens, or where nothing is plugged in, is high; the other end pulls CTS down when it has room.
            uint32_t pins = r[kScsptr2];
            if (!(pins & kDataDriven)) pins |= kDataLevel;
            if (!(pins & kClearDriven)) pins = (pins & ~kClearLevel) | (other_ && other_->ready() ? 0 : kClearLevel);
            return pins;
        }
        default: return r[address];
    }
}

void Serial::write(uint32_t address, uint32_t value) {
    Registers& r = registers();
    switch (address) {
        case kScftdr2:
            if (r[kScfcr2] & kEmptyOut) return;                    // the queue is held empty
            if (out_.size() < kQueue) out_.push_back(uint8_t(value));
            else r.refused(kScftdr2, 0, "the program sends a byte when the queue is full: it is lost");
            break;
        case kScfsr2: {
            constexpr uint32_t kCanBeCleared = kDataReady | kReceiveFull | kBreak | kSendEmpty | kSendEnd | kError;
            const uint32_t cleared = seen_ & ~value & kCanBeCleared;
            r[kScfsr2] &= ~cleared;                                // settle() sets those again whose reason is still there
            seen_ &= ~cleared;
            break;
        }
        case kScfrdr2: case kScfdr2: return r.only_shown(address, value);
        case kSclsr2: r[kSclsr2] &= value; break;
        case kScfcr2:
            r[kScfcr2] = value;
            if (value & kEmptyIn) in_.clear();
            if (value & kEmptyOut) out_.clear();
            break;
        case kScscr2:
            r[kScscr2] = value;
            if (value & kOutsideClock) r.refused(kScscr2, 0, "the program takes the speed from a pin. Nothing is connected to it: the port goes on at its own speed");
            break;
        default: r[address] = value; break;
    }
    send(wiring_.now());
    settle();
}

// ---------------------------------------------------------------------------------------------------- nobody is there
void Serial::print(uint8_t value) {
    if (value == '\n') return end_line();
    if (value == '\r') return;
    if (value == '\t' || (value >= 0x20 && value < 0x7F)) line_ += char(value);
    else {
        char text[8];
        std::snprintf(text, sizeof text, "\\x%02X", unsigned(value));
        line_ += text;
    }
    if (line_.size() >= wiring_.settings.serial_line) end_line();
}
void Serial::end_line() {
    if (line_.empty()) return;
    nue_log_write(NUE_LOG_INFO, "dreamcast.system", nullptr, 0, "serial port: %s", line_.c_str());
    line_.clear();
}

}  // namespace nue::legacy::dreamcast::system::onchip
