#include "layout.hpp"

#include "sector.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::gdrom {

namespace {

uint32_t word(const GdTrack& t, uint32_t low) { return uint32_t(t.control & 15) << 28 | 1u << 24 | (low & 0xFFFFFF); }

// A GD-ROM has two; so has a CD that somebody went on writing: `high_density` tells its last session from what came before.
bool two_sessions(const GdDisc& disc) {
    const auto& tracks = disc.tracks();
    return std::any_of(tracks.begin(), tracks.end(), [&](const GdTrack& t) { return t.high_density != tracks.front().high_density; });
}

template <class Belongs> bool table(const GdDisc& disc, bool high_end, uint32_t words[kTocWords], Belongs&& belongs) {
    std::fill_n(words, kTocWords, 0xFFFFFFFFu);
    const GdTrack *first = nullptr, *last = nullptr;
    for (const GdTrack& t : disc.tracks()) {
        if (!belongs(t) || t.number < 1 || t.number > 99) continue;
        words[t.number - 1] = word(t, t.first);
        if (!first) first = &t;
        last = &t;
    }
    if (!first) return false;
    words[99] = word(*first, uint32_t(first->number) << 16);
    words[100] = word(*last, uint32_t(last->number) << 16);
    words[101] = word(*last, disc.lead_out(high_end));
    return true;
}

}  // namespace

bool audio(const GdTrack& track) { return !(track.control & 4); }

const GdTrack* track_at(const GdDisc& disc, uint32_t fad) {
    const GdTrack* found = nullptr;
    for (const GdTrack& t : disc.tracks()) if (t.first <= fad && (!found || t.first > found->first)) found = &t;
    if (!found) return nullptr;
    // The two areas of a GD-ROM have ends of their own, and the sectors between them are no pause.
    return fad < std::max(found->end, disc.lead_out(found->high_density)) ? found : nullptr;
}

const GdTrack* track_numbered(const GdDisc& disc, uint32_t number) {
    for (const GdTrack& t : disc.tracks()) if (t.number == number) return &t;
    return nullptr;
}

bool toc(const GdDisc& disc, unsigned area, uint32_t words[kTocWords]) {
    if (disc.kind() == GdDisc::Kind::gd_rom) return table(disc, area != 0, words, [area](const GdTrack& t) { return t.high_density == (area != 0); });
    return table(disc, true, words, [area](const GdTrack&) { return area == 0; });
}

void last_session(const GdDisc& disc, uint32_t words[kTocWords]) {
    const bool two = two_sessions(disc);
    table(disc, true, words, [two](const GdTrack& t) { return !two || t.high_density; });
}

Session session(const GdDisc& disc, unsigned number) {
    const auto& tracks = disc.tracks();
    if (tracks.empty()) return {};
    const unsigned count = two_sessions(disc) ? 2 : 1;
    if (number == 0) return {uint8_t(count), disc.lead_out(true)};
    if (number > count) return {};
    const bool second = number == 2;
    for (const GdTrack& t : tracks) if (count == 1 || t.high_density == second) return {t.number, t.first};
    return {};
}

uint8_t type_of(GdDisc& disc) {
    if (disc.kind() == GdDisc::Kind::gd_rom) return kTypeGdRom;
    if (disc.kind() == GdDisc::Kind::cd_audio) return kTypeAudio;
    uint8_t sector[kWhole];
    for (const GdTrack& t : disc.tracks()) if (!audio(t) && disc.read_raw(t.first, sector)) return sector[15] == 2 ? kTypeXa : kTypeCdRom;
    return kTypeCdRom;
}

}  // namespace nue::legacy::dreamcast::system::gdrom
