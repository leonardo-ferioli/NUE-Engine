#include "nue_legacy/chd/chd.hpp"

#include "layout.hpp"
#include "sector.hpp"
#include "subchannel.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::chd {
namespace {

class ImageDisc final : public disc::Disc {
public:
    ImageDisc(std::unique_ptr<Image> image, std::vector<Stretch> stretches, const std::string& path) : image_(std::move(image)), stretches_(std::move(stretches)) {
        for (size_t i = 0; i < stretches_.size(); ++i) {
            const TrackInfo& t = image_->tracks()[i];
            tracks_.push_back({t.number, t.audio ? disc::TrackKind::audio : t.mode == 2 ? disc::TrackKind::mode2 : disc::TrackKind::mode1, stretches_[i].first, stretches_[i].end - stretches_[i].first});
        }
        if (!image_->dvd()) subchannel_.look_beside(path);
    }

    uint32_t sectors() const override { return stretches_.back().end; }
    const std::vector<disc::Track>& tracks() const override { return tracks_; }

    bool read_data(uint32_t sector, uint8_t out[disc::kDataBytes]) override {
        if (sector >= sectors()) return false;
        const size_t i = find(sector);
        const TrackInfo& track = image_->tracks()[i];
        if (track.audio) return false;
        if (!kept(i, sector)) { std::memset(out, 0, disc::kDataBytes); return true; }
        uint8_t frame[disc::kRawBytes];
        if (!read_kept(i, sector, frame)) return false;
        std::memcpy(out, frame + data_offset(track, frame), disc::kDataBytes);
        return true;
    }

    bool read_raw(uint32_t sector, uint8_t out[disc::kRawBytes]) override {
        if (sector >= sectors()) return false;
        const size_t i = find(sector);
        const TrackInfo& track = image_->tracks()[i];
        if (!kept(i, sector)) {
            if (track.audio) std::memset(out, 0, disc::kRawBytes);
            else empty_sector(track.mode, sector, out);
            return true;
        }
        if (!read_kept(i, sector, out)) return false;
        complete_sector(track, sector, out);
        return true;
    }

    void read_q(uint32_t sector, uint8_t out[12]) override {
        if (image_->dvd()) { std::memset(out, 0, 12); return; }                          // it has none
        constexpr uint8_t kData = 4, kLeadOut = 0xAA;                                    // the image does not keep the other bits of the control field (copy permitted, emphasis)
        if (sector >= sectors()) {
            make_q(image_->tracks().back().audio ? 0 : kData, kLeadOut, 1, sector - sectors(), sector, out);
            return;
        }
        const size_t i = find(sector);
        const TrackInfo& track = image_->tracks()[i];
        const Stretch& s = stretches_[i];
        const bool pause = sector < s.first;                                             // the time in the track counts down to 0, which is the last sector of the pause
        make_q(track.audio ? 0 : kData, track.number, pause ? 0 : 1, pause ? s.first - 1 - sector : sector - s.first, sector, out);
        if (subchannel_.apply(sector, out)) return;
        // What the image itself keeps, when it is a Q: many tools that wrote the subcode left P and Q empty.
        uint8_t raw[96], q[12];
        if (track.subcode != Subcode::raw || !kept(i, sector) || !image_->read_subcode(s.image_frame + (sector - s.kept), raw)) return;
        q_of_raw(raw, q);
        if (q[0] && q_is_right(q)) std::memcpy(out, q, 12);
    }

private:
    size_t find(uint32_t sector) const {
        const auto after = std::upper_bound(stretches_.begin(), stretches_.end(), sector, [](uint32_t at, const Stretch& s) { return at < s.begin; });
        return size_t(after - stretches_.begin()) - 1;                                   // the first one begins at 0, and each ends where the next begins
    }
    bool kept(size_t i, uint32_t sector) const { return sector >= stretches_[i].kept && sector < stretches_[i].kept_end; }
    bool read_kept(size_t i, uint32_t sector, uint8_t* out) { return image_->read_frame(stretches_[i].image_frame + (sector - stretches_[i].kept), out); }

    std::unique_ptr<Image> image_;
    std::vector<Stretch> stretches_;
    std::vector<disc::Track> tracks_;
    SubchannelFile subchannel_;
};

}  // namespace

std::unique_ptr<disc::Disc> open_disc(const std::string& path, std::string* error, const OpenOptions& options) {
    std::unique_ptr<Image> image = Image::open(path, error, options);
    if (!image) return nullptr;
    const auto fail = [&](const char* message) { if (error) *error = path + ": " + message; return nullptr; };
    const TrackInfo& last = image->tracks().back();
    if (last.gd_rom) return fail("the image of a GD-ROM, whose second area begins at a fixed place: it is read track by track (chd::Image), not as one disc");
    if (last.session > 1) nue_log_write(NUE_LOG_WARN, "chd", nullptr, 0, "%s: a disc of %d sessions; what lies between them is not in the image, so their tracks follow each other without a gap", path.c_str(), int(last.session));
    std::vector<Stretch> stretches;
    if (!lay_out(image->tracks(), &stretches)) return fail("the tracks of the image are longer than a disc");
    if (stretches.back().end == 0) return fail("the tracks of the image are empty");
    return std::make_unique<ImageDisc>(std::move(image), std::move(stretches), path);
}

std::unique_ptr<disc::Disc> open_disc(const std::string& path, std::string* error) { return open_disc(path, error, OpenOptions{}); }

}  // namespace nue::legacy::chd
