// A disc made of tracks: where each of them lies when its image does not say it, and the sectors of the whole.
#include "sector.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast {
namespace {

// Between two sessions of a CD: a minute and a half of lead-out behind the first one, half a minute behind the others, a minute of lead-in, and the pause of two seconds that every first track has.
constexpr uint32_t kFirstLeadOut = 6750, kLeadOut = 2250, kLeadIn = 4500, kPause = disc::kLeadIn;
constexpr uint32_t kFar = 6000;                                    // less than any distance between sessions, more than any pause
constexpr uint32_t kMostFrames = 10'000'000;                       // no disc has so many: numbers beyond are a damaged image
constexpr unsigned kMostTracks = 99;

uint32_t frames_of(const TrackImage& t) { return t.sectors - t.before; }           // from its beginning on

// What the header of the track's first sector says; 0 when the image does not keep it.
uint32_t written_address(const TrackImage& t) {
    uint8_t sector[kLargestSector];
    if (t.audio || t.sector_bytes < kRawBytes || t.before >= t.sectors || !t.data->read(t.before, sector)) return 0;
    return address_of(sector);
}

// Gives every track its session and its place.
void place(std::vector<TrackImage>& tracks, bool* gd_rom) {
    uint64_t end = kPause;                                         // FAD behind the track before
    for (size_t i = 0; i < tracks.size(); ++i) {
        TrackImage& t = tracks[i];
        const TrackImage* last = i ? &tracks[i - 1] : nullptr;
        if (!last && t.gap == kPause) t.gap = 0;                   // every disc begins with these two seconds
        const uint32_t written = t.first ? 0 : written_address(t);
        if (t.session == 0) {
            t.session = last ? last->session : uint8_t(1);
            const uint32_t known = t.first ? t.first : written;
            *gd_rom |= written == kHighDensityFad;
            if (*gd_rom) t.session = known >= kHighDensityFad ? uint8_t(2) : t.session;
            else if (last && (known > end + t.gap + t.before + kFar || (!known && !t.audio && i + 1 == tracks.size()))) ++t.session;
        }
        if (last) t.session = std::max(t.session, last->session);
        if (!t.first) {
            const bool begins = last && t.session > last->session;
            uint64_t at = end + t.gap + t.before;
            if (begins && t.gap < kFar) at = end + (last->session == 1 ? kFirstLeadOut : kLeadOut) + kLeadIn + std::max(t.gap + t.before, kPause);
            if (*gd_rom && t.session == 2 && (begins || !last)) at = kHighDensityFad;
            else if (written >= end && written != at) {            // it lies elsewhere: gaps that the image left out without saying so
                nue_log_write(NUE_LOG_INFO, "dreamcast.loader", nullptr, 0, "track %u begins at frame %u, as its sectors say, and not at %u", unsigned(i + 1), unsigned(written), unsigned(std::min<uint64_t>(at, UINT32_MAX)));
                at = written;
            }
            t.first = uint32_t(std::min<uint64_t>(at, kMostFrames + 1));
        }
        end = uint64_t(t.first) + frames_of(t) + t.after;
    }
}

class TrackDisc final : public GdDisc {
public:
    TrackDisc(std::vector<TrackImage> images, bool gd_rom) : images_(std::move(images)), failed_(images_.size()) {
        const uint8_t last_session = images_.back().session;
        bool data = false;
        for (size_t i = 0; i < images_.size(); ++i) {
            const TrackImage& t = images_[i];
            const TrackImage* next = i + 1 < images_.size() ? &images_[i + 1] : nullptr;
            GdTrack track;
            track.number = t.number;
            track.control = t.audio ? 0 : 4;
            track.high_density = gd_rom ? t.session == 2 : t.session == last_session;
            track.first = t.first;
            track.end = next && next->session == t.session ? next->first : t.first + frames_of(t) + t.after;
            tracks_.push_back(track);
            data |= !t.audio;
        }
        kind_ = gd_rom ? Kind::gd_rom : data ? Kind::cd_rom : Kind::cd_audio;
        if (gd_rom) boot_area_ = kHighDensityFad;
        else {
            uint8_t session = 0;
            for (const TrackImage& t : images_) if (!t.audio && t.session > session) { session = t.session; boot_area_ = t.first; }      // the first one with data of the last session that has any
        }
    }

    Kind kind() const override { return kind_; }
    const std::vector<GdTrack>& tracks() const override { return tracks_; }
    uint32_t lead_out(bool high_density) const override {
        if (kind_ == Kind::gd_rom && !high_density) {
            uint32_t end = kPause;
            for (const GdTrack& t : tracks_) if (!t.high_density) end = t.end;
            return end;
        }
        return kind_ == Kind::gd_rom ? std::max(kGdLeadOutFad, tracks_.back().end) : tracks_.back().end;
    }
    uint32_t boot_area() const override { return boot_area_; }

    bool read_data(uint32_t fad, uint8_t out[2048]) override {
        uint8_t kept[kLargestSector];
        size_t i = 0;
        const Found found = find(fad, &i);
        if (found == Found::nothing || images_[i].audio) return false;
        if (found == Found::empty) { std::memset(out, 0, kDataBytes); return true; }
        if (!read(i, fad, kept)) return false;
        std::memcpy(out, kept + data_offset(images_[i], kept), kDataBytes);
        return true;
    }

    bool read_raw(uint32_t fad, uint8_t out[2352]) override {
        uint8_t kept[kLargestSector] = {};
        size_t i = 0;
        const Found found = find(fad, &i);
        if (found == Found::nothing) return false;
        const TrackImage& t = images_[i];
        if (found == Found::empty) {
            if (!t.audio) complete_sector(blank(t.mode), fad, kept);
        } else {
            if (!read(i, fad, kept)) return false;
            complete_sector(t, fad, kept);
            if (t.audio && t.high_byte_first) for (uint32_t k = 0; k < kRawBytes; k += 2) std::swap(kept[k], kept[k + 1]);
        }
        std::memcpy(out, kept, kRawBytes);
        return true;
    }

private:
    enum class Found : uint8_t { nothing, kept, empty };
    static uint32_t begin_of(const TrackImage& t) { return t.first - t.before; }
    static TrackImage blank(uint8_t mode) { TrackImage t; t.mode = mode; return t; }

    Found find(uint32_t fad, size_t* index) const {
        const auto after = std::upper_bound(images_.begin(), images_.end(), fad, [](uint32_t at, const TrackImage& t) { return at < begin_of(t); });
        if (after == images_.begin()) return Found::nothing;
        *index = size_t(after - images_.begin()) - 1;
        if (fad - begin_of(images_[*index]) < images_[*index].sectors) return Found::kept;
        return fad < tracks_[*index].end ? Found::empty : Found::nothing;
    }
    bool read(size_t i, uint32_t fad, uint8_t* out) {
        if (images_[i].data->read(fad - begin_of(images_[i]), out)) return true;
        if (!failed_[i]) nue_log_write(NUE_LOG_WARN, "dreamcast.loader", nullptr, 0, "track %u cannot be read at frame %u: the image is damaged there (said once for each track)", unsigned(tracks_[i].number), unsigned(fad));
        failed_[i] = true;
        return false;
    }

    std::vector<TrackImage> images_;
    std::vector<GdTrack> tracks_;
    std::vector<bool> failed_;
    Kind kind_ = Kind::cd_audio;
    uint32_t boot_area_ = 0;
};

}  // namespace

std::unique_ptr<GdDisc> disc_from_tracks(std::vector<TrackImage> tracks, bool gd_rom, std::string* error) {
    const auto fail = [&](const std::string& message) { if (error) *error = message; return nullptr; };
    if (tracks.empty()) return fail("the image has no tracks");
    if (tracks.size() > kMostTracks) return fail("the image has more than 99 tracks");
    for (size_t i = 0; i < tracks.size(); ++i) {
        TrackImage& t = tracks[i];
        if (!t.number) t.number = i ? uint8_t(tracks[i - 1].number + 1) : uint8_t(1);
        const std::string name = "track " + std::to_string(t.number);
        if (t.number > kMostTracks || (i && t.number <= tracks[i - 1].number)) return fail(name + " follows track " + std::to_string(i ? tracks[i - 1].number : 0));
        if (!t.data || !known_sector_bytes(t.sector_bytes)) return fail(name + " has sectors of " + std::to_string(t.sector_bytes) + " bytes");
        if (t.audio && t.sector_bytes < kRawBytes) return fail(name + " has sound in sectors of " + std::to_string(t.sector_bytes) + " bytes instead of 2352");
        t.mode = t.mode == 2 || t.sector_bytes == 2336 || t.sector_bytes == 2324 ? 2 : 1;
        if (t.sectors <= t.before) return fail(name + " is empty");
        if (t.sectors > kMostFrames || t.gap > kMostFrames || t.after > kMostFrames || t.first > kMostFrames) return fail(name + " is longer than a disc");
    }
    place(tracks, &gd_rom);
    for (size_t i = 0; i < tracks.size(); ++i) {
        TrackImage& t = tracks[i];
        const std::string name = "track " + std::to_string(t.number);
        if (t.first > kMostFrames) return fail(name + " lies beyond the end of any disc");
        if (t.first < t.before) return fail(name + " has a longer pause than there is room before it");
        if (!i) continue;
        TrackImage& last = tracks[i - 1];
        if (t.first <= last.first || t.first - t.before < last.first) return fail(name + " begins at block " + std::to_string(int64_t(t.first) - disc::kLeadIn) + ", inside the track before it or in front of it");
        const uint32_t room = t.first - t.before - last.first;     // for the one before
        if (frames_of(last) > room) {
            nue_log_write(NUE_LOG_WARN, "dreamcast.loader", nullptr, 0, "track %u has %u sectors and the next one begins after %u: the rest is left out", unsigned(last.number), unsigned(frames_of(last)), unsigned(room));
            last.sectors = last.before + room;
            if (!room) return fail("track " + std::to_string(last.number) + " has no room before " + name);
        }
        last.after = std::min(last.after, room - frames_of(last));
    }
    if (gd_rom && std::none_of(tracks.begin(), tracks.end(), [](const TrackImage& t) { return t.first == kHighDensityFad && !t.audio && t.session == 2; }))
        return fail("no track with data begins at block 45000, where the program of a GD-ROM is");
    return std::make_unique<TrackDisc>(std::move(tracks), gd_rom);
}

}  // namespace nue::legacy::dreamcast
