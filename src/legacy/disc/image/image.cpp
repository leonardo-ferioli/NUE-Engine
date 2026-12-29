// The disc of every form of image: a sheet laid out, and the sources behind it.
#include "image/sheet.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

namespace nue::legacy::disc {
namespace {

class ImageDisc final : public Disc {
public:
    ImageDisc(Sheet sheet, std::vector<Stretch> stretches, std::vector<Track> tracks, Subchannel subchannel)
        : sheet_(std::move(sheet)), stretches_(std::move(stretches)), tracks_(std::move(tracks)), subchannel_(std::move(subchannel)), sectors_(stretches_.back().first + stretches_.back().sectors) {}

    uint32_t sectors() const override { return sectors_; }
    const std::vector<Track>& tracks() const override { return tracks_; }

    bool read_data(uint32_t sector, uint8_t out[kDataBytes]) override {
        if (sector >= sectors_) return false;
        const Stretch& s = at(sector);
        const SectorForm& form = sheet_.tracks[s.track].form;
        if (form.kind == TrackKind::audio) return false;
        if (s.file < 0) {
            std::memset(out, 0, kDataBytes);
            return true;
        }
        if (form.kept == kDataBytes) return load(s, sector, form, out);
        uint8_t kept[kRawBytes];
        return load(s, sector, form, kept) && take_data(form, kept, out);
    }

    bool read_raw(uint32_t sector, uint8_t out[kRawBytes]) override {
        if (sector >= sectors_) return false;
        const Stretch& s = at(sector);
        const SectorForm& form = sheet_.tracks[s.track].form;
        if (s.file < 0) {
            make_empty(form.kind, sector, out);
            return true;
        }
        if (!load(s, sector, form, out)) return false;
        complete(form, sector, out);
        return true;
    }

    void read_q(uint32_t sector, uint8_t out[12]) override {
        if (sector >= sectors_ && sector < uint32_t(0) - kLeadIn) {
            make_q(control(sheet_.tracks.back()), kLeadOut, 1, sector - sectors_, sector, out);
            return;
        }
        const bool before = sector >= sectors_;                    // the two seconds before sector 0: the differences below are right for them too, modulo 2^32
        const Stretch* s = before ? nullptr : &at(sector);
        const uint32_t t = s ? s->track : 0;
        const bool pause = !s || s->index == 0;
        const uint32_t first = tracks_[t].first;
        make_q(control(sheet_.tracks[t]), tracks_[t].number, s ? s->index : uint8_t(0), pause ? first - 1 - sector : sector - first, sector, out);
        if (s) subchannel_.apply(sector, s->file < 0 ? -1 : int64_t(s->stored) + (sector - s->first), out);
    }

private:
    static uint8_t control(const SheetTrack& track) { return uint8_t(track.flags | (track.form.kind == TrackKind::audio ? 0 : 4)); }

    const Stretch& at(uint32_t sector) const {                     // they follow each other from sector 0
        return *std::prev(std::upper_bound(stretches_.begin(), stretches_.end(), sector, [](uint32_t wanted, const Stretch& s) { return wanted < s.first; }));
    }
    bool load(const Stretch& s, uint32_t sector, const SectorForm& form, uint8_t* out) {
        const SheetFile& file = sheet_.files[size_t(s.file)];
        if (file.source->read(s.offset + uint64_t(sector - s.first) * form.stride, out, form.kept)) return true;
        if (!told_) nue_log_write(NUE_LOG_ERROR, "disc", nullptr, 0, "%s: sector %u cannot be read. This is said once", file.name.c_str(), unsigned(sector));
        told_ = true;
        return false;
    }

    Sheet sheet_;
    std::vector<Stretch> stretches_;
    std::vector<Track> tracks_;
    Subchannel subchannel_;
    uint32_t sectors_;
    bool told_ = false;
};

}  // namespace

std::unique_ptr<Disc> make_disc(Sheet sheet, Subchannel subchannel, std::string* error) {
    std::vector<Stretch> stretches;
    std::vector<Track> tracks;
    if (!lay_out(sheet, &stretches, &tracks, error)) return nullptr;
    return std::make_unique<ImageDisc>(std::move(sheet), std::move(stretches), std::move(tracks), std::move(subchannel));
}

}  // namespace nue::legacy::disc
