// Music: what is played, how often, and where it is now. The place is worked out from the clock, 75 sectors a second; the samples for the sound chip are read from there.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::gdrom {

inline constexpr uint32_t kForEver = 15;                           // repeats

class Audio {
public:
    enum class State : uint8_t { none, playing, paused, ended, failed };
    Audio(machine::Bus& bus, uint32_t slack) : bus_(bus), slack_(slack) {}

    void play(uint32_t first, uint32_t end, uint32_t repeats, uint64_t start);                 // [first, end), and that many times more; from `start` on, when the disc turns
    void pause();
    void go_on();                                                  // after pause()
    bool move(uint32_t fad);                                       // to another place in what is played, and paused there. False when it is not in it
    void stop() { state_ = State::none; }                          // nothing is known about music any more
    void fail() { state_ = State::failed; }

    State state() { look(); return state_; }
    uint32_t fad() { look(); return fad_; }                        // of the last sector when it has ended
    uint32_t repeats() { look(); return left_; }                   // still to come
    uint32_t first() const { return first_; }
    uint32_t end() const { return end_; }
    bool has_place() { const State s = state(); return s != State::none && s != State::failed; }

    void samples(GdDisc* disc, int16_t* stereo, uint32_t frames);

private:
    void look();                                                   // brings the state up to now
    uint64_t passed() const { return kept_ + (state_ == State::playing && bus_.now() > since_ ? bus_.now() - since_ : 0); }      // cycles since play(), without the pauses
    uint64_t frame_of_time() const { return passed() * 441 / (kClock / 100); }                                       // counted from play(), through all repeats
    void sector(GdDisc* disc, uint32_t fad);

    machine::Bus& bus_;
    const uint32_t slack_;
    State state_ = State::none;
    uint32_t first_ = 0, end_ = 0, repeats_ = 0;
    uint64_t since_ = 0, kept_ = 0;                                // playing since then, and so much before that
    uint32_t fad_ = 0, left_ = 0;                                  // as look() found them
    uint64_t cursor_ = 0;                                          // the next frame for the sound chip
    uint32_t held_ = 0;                                            // the sector in `bytes_`, 0: none
    alignas(2) uint8_t bytes_[2352] = {};
};

}  // namespace nue::legacy::dreamcast::system::gdrom
