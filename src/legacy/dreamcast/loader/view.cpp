// A disc of this console as the module `disc` sees discs, for its file system.
#include "nue_legacy/dreamcast/loader/disc.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast {
namespace {

class BootView final : public disc::Disc {
public:
    explicit BootView(GdDisc& disc) : disc_(disc) {
        for (const GdTrack& t : disc.tracks()) {
            uint8_t sector[disc::kRawBytes];
            disc::Track track;
            track.number = t.number;
            track.kind = !(t.control & 4) ? disc::TrackKind::audio : disc.read_raw(t.first, sector) && sector[15] == 1 ? disc::TrackKind::mode1 : disc::TrackKind::mode2;
            track.first = t.first - disc::kLeadIn;
            track.sectors = t.end - t.first;
            tracks_.push_back(track);
        }
    }

    uint32_t sectors() const override { return disc_.lead_out(true) - disc::kLeadIn; }
    const std::vector<disc::Track>& tracks() const override { return tracks_; }
    bool read_data(uint32_t sector, uint8_t out[disc::kDataBytes]) override { return sector < sectors() && disc_.read_data(address(sector), out); }
    bool read_raw(uint32_t sector, uint8_t out[disc::kRawBytes]) override { return sector < sectors() && disc_.read_raw(address(sector), out); }

    // Position within the track and on the disc; before the track that comes next, its pause counts down to 0.
    void read_q(uint32_t sector, uint8_t out[12]) override {
        std::memset(out, 0, 12);
        const uint32_t end = sectors(), at = std::min(sector, end);
        const disc::Track* track = nullptr;
        for (const disc::Track& t : tracks_) if (t.first <= at || !track) track = &t;
        const bool out_of_disc = sector >= end;
        out[0] = uint8_t(track->kind == disc::TrackKind::audio ? 0x01 : 0x41);
        out[1] = out_of_disc ? uint8_t(0xAA) : disc::to_bcd(track->number);
        out[2] = at < track->first ? uint8_t(0) : uint8_t(1);
        const uint32_t from = out_of_disc ? sector - end : at < track->first ? track->first - at : at - track->first;
        write_time(out + 3, from);
        write_time(out + 7, sector + disc::kLeadIn);
        uint32_t sum = 0;                                          // CRC-16 of x^16 + x^12 + x^5 + 1, stored inverted
        for (int i = 0; i < 10; ++i) {
            sum ^= uint32_t(out[i]) << 8;
            for (int bit = 0; bit < 8; ++bit) sum = (sum & 0x8000 ? sum << 1 ^ 0x1021 : sum << 1) & 0xFFFF;
        }
        out[10] = uint8_t(~sum >> 8);
        out[11] = uint8_t(~sum);
    }

private:
    // The file system's own descriptors are the only thing that is looked for at a fixed place of the disc: everything that they lead to is by its block.
    uint32_t address(uint32_t sector) const { return sector >= kBootSectors && sector < 2 * kBootSectors ? disc_.boot_area() + sector : sector + disc::kLeadIn; }
    static void write_time(uint8_t* out, uint32_t frames) {
        out[0] = disc::to_bcd(uint8_t(frames / 75 / 60));
        out[1] = disc::to_bcd(uint8_t(frames / 75 % 60));
        out[2] = disc::to_bcd(uint8_t(frames % 75));
    }

    GdDisc& disc_;
    std::vector<disc::Track> tracks_;
};

}  // namespace

std::unique_ptr<disc::Disc> boot_view(GdDisc& disc) { return std::make_unique<BootView>(disc); }

}  // namespace nue::legacy::dreamcast
