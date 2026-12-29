#include "flow.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dreamcast::system::holly {

Flow::Flow(machine::Bus& bus, uint32_t piece, Move move, std::function<void()> end)
    : bus_(bus), piece_(piece), move_(std::move(move)), end_(std::move(end)), event_([this](uint64_t when) { tick(when); }) {}

Flow::~Flow() { bus_.clock().cancel(event_); }

void Flow::start(uint32_t bytes, uint64_t rate) {
    bytes_ = bytes;
    rate_ = rate;
    moved_ = base_ = 0;
    since_ = bus_.now();
    state_ = State::running;
    arm();
}

void Flow::drop() {
    bus_.clock().cancel(event_);
    state_ = State::idle;
}

void Flow::stop() {
    reach(bus_.now());
    drop();
}

void Flow::pause() {
    reach(bus_.now());
    if (state_ != State::running) return;
    bus_.clock().cancel(event_);
    state_ = State::paused;
}

void Flow::go_on() {
    if (moving_) more_ = true;
    if (moving_ || (state_ != State::paused && state_ != State::waiting)) return;
    base_ = moved_;
    since_ = bus_.now();
    state_ = State::running;
    arm();
}

uint32_t Flow::moved() {
    reach(bus_.now());
    return moved_;
}

// Moves what the time up to `time` is enough for.
void Flow::reach(uint64_t time) {
    if (state_ != State::running || moving_) return;
    const uint32_t left = bytes_ - base_;
    const uint64_t passed = time > since_ ? time - since_ : 0;
    const uint32_t due = base_ + (passed >= time_of(left, rate_) ? left : uint32_t(passed * rate_ / kClock) & ~31u);              // here passed * rate_ is below left * kClock
    moving_ = true;
    while (state_ == State::running && moved_ < due) {
        const uint32_t asked = std::min(due - moved_, piece_);
        more_ = false;
        const uint32_t given = std::min(move_(moved_, asked), asked);
        moved_ += given;
        if (given == asked || state_ != State::running) continue;
        if (more_) {                                               // the source had more before we knew that it had too little
            base_ = moved_;
            since_ = time;
            arm();
        } else {
            bus_.clock().cancel(event_);
            state_ = State::waiting;
        }
        break;
    }
    moving_ = false;
}

// The next event: when there is time for one more piece, or for the rest.
void Flow::arm() {
    const uint32_t next = bytes_ - moved_ > piece_ ? moved_ + piece_ : bytes_;
    bus_.clock().at(event_, since_ + std::max<uint64_t>(time_of(next - base_, rate_), 1));
}

void Flow::tick(uint64_t when) {
    reach(when);
    if (state_ != State::running) return;
    if (moved_ < bytes_) {
        if (!event_.armed()) arm();
        return;
    }
    bus_.clock().cancel(event_);
    state_ = State::idle;
    end_();
}

}  // namespace nue::legacy::dreamcast::system::holly
