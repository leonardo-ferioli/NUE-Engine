// The time a transfer takes. Bytes move at a steady rate; at any moment, those have moved that the time so far is enough for, in whole steps of 32. So a register that counts can be read whenever the program likes,
// and a transfer that is stopped or held up has moved exactly what its registers say. In between, an event moves a piece whenever there is time for one, and the last one ends the transfer.
//
// Channel 2, the disc, G2 and the PowerVR2 each have one. What the bytes are is their business.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/machine/bus.hpp"

#include <cstdint>
#include <functional>

namespace nue::legacy::dreamcast::system::holly {

// Processor cycles that `units` take at `rate` units a second, rounded up; none when the rate is 0. Up to 2^34 units.
constexpr uint64_t time_of(uint64_t units, uint64_t rate) { return rate ? (units * kClock + rate - 1) / rate : 0; }

class Flow {
public:
    // Moves the bytes [at, at + bytes) of the transfer and returns how many of them it could. Fewer: the flow waits for go_on().
    using Move = std::function<uint32_t(uint32_t at, uint32_t bytes)>;

    Flow(machine::Bus& bus, uint32_t piece, Move move, std::function<void()> end);              // `piece`: 32 or a multiple of it. `end` is called from an event, after the last byte
    ~Flow();
    Flow(const Flow&) = delete;
    Flow& operator=(const Flow&) = delete;

    void start(uint32_t bytes, uint64_t rate);
    void stop();                                                   // what is due moves, and that was all: `end` is not called
    void drop();                                                   // over at once: what was due does not move either
    void pause();
    void go_on();                                                  // after pause(), or when there is more to move. While it runs: nothing

    bool busy() const { return state_ != State::idle; }            // started and not over
    bool held() const { return state_ == State::paused; }
    uint32_t bytes() const { return bytes_; }
    uint32_t moved();                                              // brings it up to now. After the end it keeps its value

private:
    enum class State : uint8_t { idle, running, paused, waiting };
    void reach(uint64_t time);
    void arm();
    void tick(uint64_t when);

    machine::Bus& bus_;
    const uint32_t piece_;
    Move move_;
    std::function<void()> end_;
    machine::Event event_;
    State state_ = State::idle;
    bool moving_ = false, more_ = false;                           // inside of move_; go_on() was called there
    uint32_t bytes_ = 0, moved_ = 0;
    uint64_t rate_ = 0;
    uint64_t since_ = 0;                                           // it has been running without a break since then,
    uint32_t base_ = 0;                                            // and had moved this much
};

}  // namespace nue::legacy::dreamcast::system::holly
