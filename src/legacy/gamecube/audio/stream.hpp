// Between the disc interface, which gives the bytes of a track as they are on the disc, and the audio interface, which wants its sound as the drive sends it.
#pragma once
#include "nue_legacy/gamecube/audio/audio.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <utility>

namespace nue::legacy::gamecube::audio {

class Stream {
public:
    explicit Stream(std::function<bool(std::span<uint8_t>)> disc) : disc_(std::move(disc)) {}
    bool operator()(std::span<uint8_t> sound) {                     // 28 frames
        uint8_t block[32];
        int16_t frames[56];
        if (sound.size() != sizeof(frames) || !disc_(block)) {
            std::fill(std::begin(history_), std::end(history_), 0); // the next track begins from silence
            return false;
        }
        decode_dtk(block, history_, frames);
        std::memcpy(sound.data(), frames, sizeof(frames));
        return true;
    }
private:
    std::function<bool(std::span<uint8_t>)> disc_;
    int32_t history_[4] = {};
};

}  // namespace nue::legacy::gamecube::audio
