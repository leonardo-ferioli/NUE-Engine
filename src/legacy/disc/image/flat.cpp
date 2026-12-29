// One file with one sector after the other and no sheet: .iso, .bin, .img, and what a .cso holds. Nothing says how long a sector is, so the pattern of a sector or the descriptor of a file system has to show it.
#include "image/forms.hpp"

#include <cstring>

namespace nue::legacy::disc {
namespace {

constexpr uint32_t kDescriptor = 16;                               // the sector with the first volume descriptor

bool descriptor_at(Source& image, uint64_t offset) {
    uint8_t bytes[6];
    return offset + sizeof bytes <= image.size() && image.read(offset, bytes, sizeof bytes) && std::memcmp(bytes + 1, "CD001", 5) == 0;
}

bool sync_at(Source& image, uint64_t offset, uint8_t* mode) {
    uint8_t header[kHeader];
    if (offset + sizeof header > image.size() || !image.read(offset, header, sizeof header) || !has_sync(header)) return false;
    *mode = header[15] & 3;
    return true;
}

struct Guess { SectorForm form; uint32_t lead_in = 0; };

bool look(Source& image, Guess* out) {
    constexpr uint16_t kWithSubcode = kRawBytes + kSubcodeBytes;
    uint8_t mode = 0, next = 0;
    if (sync_at(image, 0, &mode)) {
        out->form.stride = !sync_at(image, kRawBytes, &next) && sync_at(image, kWithSubcode, &next) ? kWithSubcode : uint16_t(kRawBytes);
        if (mode != 1 && mode != 2) sync_at(image, uint64_t(kDescriptor) * out->form.stride, &mode);        // nothing in the first sector
        out->form.kind = mode == 1 ? TrackKind::mode1 : TrackKind::mode2;
        out->lead_in = stored_lead_in(image, out->form.stride);
        return true;
    }
    static constexpr struct { TrackKind kind; uint16_t kept, stride, data; } kForms[] = {
        {TrackKind::mode2, 2048, 2048, 0},                         // an .iso does not say its mode
        {TrackKind::mode2, 2336, 2336, 8},
        {TrackKind::mode2, 2352, 2352, 24},                        // whole sectors of which the first is damaged
        {TrackKind::mode1, 2352, 2352, 16},
    };
    for (const uint32_t lead_in : {0u, kLeadIn}) for (const auto& f : kForms) {
        if (!descriptor_at(image, uint64_t(lead_in + kDescriptor) * f.stride + f.data)) continue;
        out->form.kind = f.kind;
        out->form.kept = f.kept;
        out->form.stride = f.stride;
        out->lead_in = lead_in;
        return true;
    }
    return false;
}

}  // namespace

bool read_flat(const std::string& name, std::shared_ptr<Source> source, Sheet* sheet, Subchannel* subchannel, std::string* error) {
    Guess guess;
    if (!look(*source, &guess)) {
        *error = "it is no disc image with data: it does not begin with a whole sector, and there is no volume descriptor of ISO 9660 in sector 16. An encrypted image looks like this too, and is not read; one with sound alone needs its .cue";
        return false;
    }
    if (guess.form.stride > kRawBytes) subchannel->use(source, kRawBytes, guess.form.stride);
    SheetTrack track;
    track.form = guess.form;
    track.indexes.push_back({1, 0, 0});
    sheet->tracks.push_back(std::move(track));
    sheet->files.push_back({name, std::move(source)});
    sheet->lead_in = guess.lead_in;
    return true;
}

}  // namespace nue::legacy::disc
