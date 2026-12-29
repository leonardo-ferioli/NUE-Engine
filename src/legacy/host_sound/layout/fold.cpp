#include "layout/fold.hpp"

#include <algorithm>
#include <array>

namespace nue::legacy::host_sound {
namespace {
enum class Speaker : uint8_t { FrontLeft, FrontRight, Centre, Low, BackLeft, BackRight, SideLeft, SideRight, Both };
using Speakers = std::array<Speaker, kMostChannels>;

Speakers speakers(uint32_t channels) {
    using enum Speaker;
    if (channels == 1) return {Both};
    if (channels == 4) return {FrontLeft, FrontRight, BackLeft, BackRight};
    return {FrontLeft, FrontRight, Centre, Low, BackLeft, BackRight, SideLeft, SideRight};
}

// How much of a speaker belongs to the left side.
float leftness(Speaker s) {
    switch (s) {
    case Speaker::FrontLeft: case Speaker::BackLeft: case Speaker::SideLeft: return 1;
    case Speaker::FrontRight: case Speaker::BackRight: case Speaker::SideRight: return 0;
    default: return 0.5f;
    }
}
}  // namespace

Fold::Fold(uint32_t from, uint32_t to) : from_(std::min(from, kMostChannels)), to_(std::min(to, kMostChannels)) {
    constexpr float kLess = 0.70710678f;                    // -3 dB
    const Speakers in = speakers(from_), out = speakers(to_);
    const auto find = [&](Speaker s) {
        const auto at = std::find(out.begin(), out.begin() + to_, s);
        return at == out.begin() + to_ ? -1 : int(at - out.begin());
    };
    const auto add = [&](uint32_t source, int target, float weight) {
        if (target < 0) return;
        const float own = leftness(in[source]), left = own == 0.5f ? leftness(out[size_t(target)]) : own;
        left_[target][source] += weight * left;
        right_[target][source] += weight * (1 - left);
    };
    for (uint32_t s = 0; s < from_; ++s) {
        if (to_ == 1) {                                     // the middle of everything but the low channel
            if (in[s] != Speaker::Low) add(s, 0, 1 / float(from_ >= 6 ? from_ - 1 : from_));
            continue;
        }
        if (const int same = find(in[s]); same >= 0) { add(s, same, 1); continue; }
        const auto either = [&](Speaker first, Speaker otherwise) { const int at = find(first); add(s, at >= 0 ? at : find(otherwise), kLess); };
        switch (in[s]) {
        case Speaker::Both: add(s, find(Speaker::FrontLeft), 1); add(s, find(Speaker::FrontRight), 1); break;
        case Speaker::Centre: add(s, find(Speaker::FrontLeft), kLess); add(s, find(Speaker::FrontRight), kLess); break;
        case Speaker::BackLeft: either(Speaker::SideLeft, Speaker::FrontLeft); break;
        case Speaker::BackRight: either(Speaker::SideRight, Speaker::FrontRight); break;
        case Speaker::SideLeft: either(Speaker::BackLeft, Speaker::FrontLeft); break;
        case Speaker::SideRight: either(Speaker::BackRight, Speaker::FrontRight); break;
        default: break;
        }
    }
    if (to_ == 2 && from_ >= 6)
        for (uint32_t t = 0; t < to_; ++t)
            for (uint32_t s = 0; s < from_; ++s) { left_[t][s] *= 0.5f; right_[t][s] *= 0.5f; }
}

void Fold::frame(const float* in, float* out, float left, float right) const {
    for (uint32_t t = 0; t < to_; ++t) {
        float l = 0, r = 0;
        for (uint32_t s = 0; s < from_; ++s) { l += left_[t][s] * in[s]; r += right_[t][s] * in[s]; }
        out[t] = l * left + r * right;
    }
}

}  // namespace nue::legacy::host_sound
