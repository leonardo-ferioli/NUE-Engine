#include "audio.hpp"

#include "layout.hpp"
#include "nue_legacy/machine/endian.hpp"
#include "sector.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast::system::gdrom {

static_assert(kSectorsASecond * kSamplesASector == 44100 && kWhole == 4 * kSamplesASector);

void Audio::play(uint32_t first, uint32_t end, uint32_t repeats, uint64_t start) {
    first_ = fad_ = first;
    end_ = std::max(end, first + 1);
    repeats_ = left_ = std::min(repeats, kForEver);
    since_ = start;
    kept_ = cursor_ = 0;
    held_ = 0;
    state_ = State::playing;
}

void Audio::pause() {
    look();
    if (state_ != State::playing) return;
    kept_ = passed();
    state_ = State::paused;
}

void Audio::go_on() {
    if (state_ != State::paused) return;
    since_ = bus_.now();
    state_ = State::playing;
}

bool Audio::move(uint32_t fad) {
    if (!has_place() || fad < first_ || fad >= end_) return false;
    const uint64_t sectors = uint64_t(repeats_ == kForEver ? 0 : repeats_ - left_) * (end_ - first_) + (fad - first_);
    kept_ = (sectors * kClock + kSectorsASecond - 1) / kSectorsASecond;                         // the first cycle of that sector
    fad_ = fad;
    cursor_ = sectors * kSamplesASector;
    state_ = State::paused;
    return true;
}

void Audio::look() {
    if (state_ != State::playing) return;
    const uint64_t sectors = passed() * kSectorsASecond / kClock, length = end_ - first_, pass = sectors / length;
    if (repeats_ != kForEver && pass > repeats_) {
        state_ = State::ended;
        fad_ = end_ - 1;
        left_ = 0;
        return;
    }
    fad_ = first_ + uint32_t(sectors % length);
    left_ = repeats_ == kForEver ? kForEver : repeats_ - uint32_t(pass);
}

void Audio::sector(GdDisc* disc, uint32_t fad) {
    if (held_ == fad) return;
    held_ = fad;
    const GdTrack* track = disc ? track_at(*disc, fad) : nullptr;
    if (!track || !gdrom::audio(*track) || !disc->read_raw(fad, bytes_)) std::memset(bytes_, 0, sizeof bytes_);
}

// The sound chip makes its samples in portions, some time before or after the moment they are for. So they are given one after the other, and the clock only corrects them when both have grown apart.
void Audio::samples(GdDisc* disc, int16_t* stereo, uint32_t frames) {
    look();
    if (state_ != State::playing) {
        std::fill_n(stereo, size_t(frames) * 2, int16_t(0));
        return;
    }
    const uint64_t now = frame_of_time();
    if (cursor_ > now + slack_ || cursor_ + slack_ < now) cursor_ = now;
    const uint64_t length = uint64_t(end_ - first_) * kSamplesASector;
    while (frames) {
        if (repeats_ != kForEver && cursor_ / length > repeats_) {
            std::fill_n(stereo, size_t(frames) * 2, int16_t(0));
            return;
        }
        const uint32_t at = uint32_t(cursor_ % length), from = at % kSamplesASector, count = std::min(frames, kSamplesASector - from);
        sector(disc, first_ + at / kSamplesASector);
        for (uint32_t i = 0; i < 2 * count; ++i) stereo[i] = machine::load_le<int16_t>(bytes_ + 4 * from + 2 * i);
        stereo += 2 * count;
        cursor_ += count;
        frames -= count;
    }
}

}  // namespace nue::legacy::dreamcast::system::gdrom
