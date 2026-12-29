// A compressed disc image (.chd) as a disc of the Dreamcast. Everything is in this header, so the module does not depend on `chd`: a program that wants these images links nue_legacy_chd as well.
//
//   auto image = chd::Image::open("game.chd", &error);
//   auto disc = image ? from_chd(std::move(image), &error) : nullptr;
#pragma once

#include "nue_legacy/chd/chd.hpp"
#include "nue_legacy/dreamcast/loader/disc.hpp"

#include <utility>

namespace nue::legacy::dreamcast {

namespace detail {
class ChdTrack final : public TrackData {
public:
    ChdTrack(std::shared_ptr<chd::Image> image, uint32_t first) : image_(std::move(image)), first_(first) {}
    bool read(uint32_t index, uint8_t out[2448]) override { return image_->read_frame(first_ + index, out); }
private:
    std::shared_ptr<chd::Image> image_;
    uint32_t first_;
};
}  // namespace detail

inline std::unique_ptr<GdDisc> from_chd(std::shared_ptr<chd::Image> image, std::string* error = nullptr) {
    if (!image || image->dvd() || image->tracks().empty()) { if (error) *error = "the compressed image is not one of a CD or a GD-ROM"; return nullptr; }
    const std::vector<chd::TrackInfo>& infos = image->tracks();
    const bool gd_rom = infos[0].gd_rom;
    std::vector<TrackImage> tracks;
    for (const chd::TrackInfo& info : infos) {
        TrackImage t;
        t.data = std::make_shared<detail::ChdTrack>(image, info.image_frame);
        t.sectors = info.frames - info.pad;                        // the image fills a track up to where the next one begins, and says with how many
        t.after = info.pad + info.postgap;
        t.sector_bytes = info.sector_bytes;
        t.audio = info.audio;
        t.mode = info.mode;
        t.number = info.number;
        // Which session a CD's track is in: most images do not say it. With all of them in the first one it is not known.
        t.session = gd_rom ? (info.number >= 3 ? 2 : 1) : infos.back().session > 1 ? info.session : uint8_t(0);
        (info.pregap_in_image ? t.before : t.gap) = info.pregap;
        tracks.push_back(std::move(t));
    }
    return disc_from_tracks(std::move(tracks), gd_rom, error);
}

// The image must outlive the disc.
inline std::unique_ptr<GdDisc> from_chd(chd::Image& image, std::string* error = nullptr) { return from_chd(std::shared_ptr<chd::Image>(&image, [](chd::Image*) {}), error); }

}  // namespace nue::legacy::dreamcast
