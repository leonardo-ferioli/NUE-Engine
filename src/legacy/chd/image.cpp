#include "nue_legacy/chd/chd.hpp"

#include "hunks.hpp"
#include "tracks.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::chd {
namespace {

class HunkImage final : public Image {
public:
    HunkImage(std::unique_ptr<Hunks> hunks, Contents contents) : hunks_(std::move(hunks)), contents_(std::move(contents)), in_hunk_(hunks_->hunk_bytes() / hunks_->unit_bytes()) {}

    const std::vector<TrackInfo>& tracks() const override { return contents_.tracks; }
    uint32_t frames() const override { return contents_.frames; }
    bool dvd() const override { return contents_.dvd; }

    bool read_frame(uint32_t image_frame, uint8_t out[2352]) override {
        const uint8_t* unit = this->unit(image_frame);
        if (!unit) return false;
        const TrackInfo& track = track_at(image_frame);
        std::memcpy(out, unit, track.sector_bytes);
        std::memset(out + track.sector_bytes, 0, 2352 - track.sector_bytes);
        if (track.audio && !contents_.audio_little_endian)
            for (size_t i = 0; i < 2352; i += 2) std::swap(out[i], out[i + 1]);
        return true;
    }

    bool read_subcode(uint32_t image_frame, uint8_t out[96]) override {
        if (contents_.dvd || image_frame >= contents_.frames || track_at(image_frame).subcode == Subcode::none) return false;
        const uint8_t* unit = this->unit(image_frame);
        if (!unit) return false;
        std::memcpy(out, unit + track_at(image_frame).sector_bytes, 96);                 // right behind the bytes of the sector, however few they are
        return true;
    }

private:
    const uint8_t* unit(uint32_t image_frame) {
        if (image_frame >= contents_.frames) return nullptr;
        const uint8_t* hunk = hunks_->hunk(image_frame / in_hunk_);
        return hunk ? hunk + size_t(image_frame % in_hunk_) * hunks_->unit_bytes() : nullptr;
    }
    // The last one that begins there or before; the frames that fill a track up count with it.
    const TrackInfo& track_at(uint32_t image_frame) const {
        const auto after = std::upper_bound(contents_.tracks.begin(), contents_.tracks.end(), image_frame, [](uint32_t frame, const TrackInfo& t) { return frame < t.image_frame; });
        return after == contents_.tracks.begin() ? *after : *(after - 1);
    }

    std::unique_ptr<Hunks> hunks_;
    Contents contents_;
    uint32_t in_hunk_;                                             // sectors
};

}  // namespace

std::unique_ptr<Image> Image::open(const std::string& path, std::string* error, const OpenOptions& options) {
    std::unique_ptr<Hunks> hunks = Hunks::open(path, options.cached_hunks, error);
    if (!hunks) return nullptr;
    Contents contents;
    std::string message;
    if (!read_contents(hunks->records(), hunks->unit_bytes(), hunks->logical_bytes(), &contents, &message)) {
        if (error) *error = path + ": " + message;
        return nullptr;
    }
    return std::make_unique<HunkImage>(std::move(hunks), std::move(contents));
}

std::unique_ptr<Image> Image::open(const std::string& path, std::string* error) { return open(path, error, OpenOptions{}); }

}  // namespace nue::legacy::chd
