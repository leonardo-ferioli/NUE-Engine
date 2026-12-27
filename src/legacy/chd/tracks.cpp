// The meaning of the records is that of MAME (src/lib/util/cdrom.cpp, BSD-3-Clause, read at d9c2ae35): a line of names and values for each track, or one table of numbers in the oldest images.
#include "tracks.hpp"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string_view>

namespace nue::legacy::chd {
namespace {

constexpr uint32_t kFrameBytes = 2448, kDvdBytes = 2048;
constexpr uint32_t kTrackStep = 4;                                 // chdman fills each track up to a multiple of this
constexpr unsigned kMostTracks = 99;

struct Kind { std::string_view name; uint8_t mode; uint32_t bytes; };
// In the order of the numbers that the oldest table has.
constexpr Kind kKinds[] = {{"MODE1", 1, 2048}, {"MODE1_RAW", 1, 2352}, {"MODE2", 2, 2336}, {"MODE2_FORM1", 2, 2048}, {"MODE2_FORM2", 2, 2324}, {"MODE2_FORM_MIX", 2, 2336}, {"MODE2_RAW", 2, 2352}, {"AUDIO", 0, 2352}};
constexpr Kind kOtherNames[] = {{"MODE1/2048", 1, 2048}, {"MODE1/2352", 1, 2352}, {"MODE2/2336", 2, 2336}, {"MODE2/2048", 2, 2048}, {"MODE2/2324", 2, 2324}, {"MODE2/2352", 2, 2352}, {"CDI/2352", 2, 2352}, {"CDG", 0, 2352}};

const Kind* kind_of(std::string_view name) {
    for (const Kind& k : kKinds) if (k.name == name) return &k;
    for (const Kind& k : kOtherNames) if (k.name == name) return &k;
    return nullptr;
}

// One record: "TRACK:2 TYPE:AUDIO SUBTYPE:NONE FRAMES:14035 PREGAP:150 PGTYPE:VAUDIO PGSUB:NONE POSTGAP:0".
class Line {
public:
    explicit Line(std::string_view text) : text_(text) {}
    std::optional<std::string_view> word(std::string_view name) const {
        for (size_t at = 0; at < text_.size();) {
            const size_t end = std::min(text_.find(' ', at), text_.size());
            const std::string_view piece = text_.substr(at, end - at);
            if (piece.size() > name.size() && piece.substr(0, name.size()) == name && piece[name.size()] == ':') return piece.substr(name.size() + 1);
            at = end + 1;
        }
        return std::nullopt;
    }
    // A number that must be there, or one that is 0 when it is not. False when it is no number, or one that no disc has.
    bool number(std::string_view name, bool needed, uint32_t* out) const {
        const auto value = word(name);
        *out = 0;
        if (!value) return !needed;
        const auto [end, wrong] = std::from_chars(value->data(), value->data() + value->size(), *out);
        return wrong == std::errc() && end == value->data() + value->size() && *out <= 10'000'000;
    }
private:
    std::string_view text_;
};

bool read_track(const std::string& text, bool gd_rom, TrackInfo* t) {
    const Line line(text);
    uint32_t number = 0;
    const Kind* kind = kind_of(line.word("TYPE").value_or(""));
    if (!kind || !line.number("TRACK", true, &number) || number == 0 || number > kMostTracks || !line.number("FRAMES", true, &t->frames)) return false;
    if (!line.number("PREGAP", false, &t->pregap) || !line.number("POSTGAP", false, &t->postgap) || !line.number("PAD", false, &t->pad)) return false;
    t->number = uint8_t(number);
    t->mode = kind->mode;
    t->audio = kind->mode == 0;
    t->sector_bytes = kind->bytes;
    t->gd_rom = gd_rom;
    const std::string_view subcode = line.word("SUBTYPE").value_or("NONE");
    t->subcode = subcode == "RW_RAW" ? Subcode::raw : subcode == "RW" ? Subcode::packed : Subcode::none;
    // The type of the pregap has a V before it when the image has its sectors.
    const std::string_view pregap = line.word("PGTYPE").value_or("");
    if (t->pregap && !pregap.empty() && pregap[0] == 'V') {
        if (!kind_of(pregap.substr(1))) return false;
        t->pregap_in_image = true;
    }
    return t->pad <= t->frames && (!t->pregap_in_image || t->pregap <= t->frames);
}

// The oldest table: how many tracks, then for each: type, subcode, bytes of a sector, bytes of its subcode, frames, frames that fill it up. In the byte order of whoever wrote it.
bool read_table(const std::vector<uint8_t>& bytes, std::vector<TrackInfo>* tracks) {
    if (bytes.size() < 4) return false;
    const bool big = bytes[0] == 0;                                // at most 99 tracks: the byte that is not 0 is the first or the last
    const auto word = [&](size_t index) {
        const uint8_t* b = &bytes[index * 4];
        return big ? uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3] : uint32_t(b[3]) << 24 | uint32_t(b[2]) << 16 | uint32_t(b[1]) << 8 | b[0];
    };
    const uint32_t count = word(0);
    if (count == 0 || count > kMostTracks || bytes.size() < 4 + size_t(count) * 24) return false;
    uint64_t at = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const size_t first = 1 + size_t(i) * 6;
        const uint32_t type = word(first), subcode = word(first + 1), sector = word(first + 2), frames = word(first + 4), extra = word(first + 5);
        if (type >= std::size(kKinds) || kKinds[type].bytes != sector || at > 0xFFFFFFFF) return false;
        TrackInfo t;
        t.number = uint8_t(i + 1);
        t.mode = kKinds[type].mode;
        t.audio = t.mode == 0;
        t.sector_bytes = sector;
        t.frames = frames;
        t.image_frame = uint32_t(at);
        t.subcode = subcode == 0 ? Subcode::packed : subcode == 1 ? Subcode::raw : Subcode::none;
        tracks->push_back(t);
        at += uint64_t(frames) + extra;
    }
    return true;
}

}  // namespace

bool read_contents(const std::vector<Record>& records, uint32_t unit_bytes, uint64_t logical_bytes, Contents* out, std::string* error) {
    constexpr uint32_t kTrack2 = record_tag("CHT2"), kTrack = record_tag("CHTR"), kGdTrack = record_tag("CHGD"), kOldGdTrack = record_tag("CHGT");
    const auto fail = [&](const std::string& message) { if (error) *error = message; return false; };
    *out = {};
    const Record* table = nullptr;
    bool dvd = false, disk = false, film = false;
    uint8_t session = 0;                                           // of the tracks that follow, in images whose session records say no track
    std::vector<uint32_t> sessions;                                // the first track of each, when they do
    for (const Record& record : records) {
        if (record.tag == kTrack2 || record.tag == kTrack || record.tag == kGdTrack || record.tag == kOldGdTrack) {
            TrackInfo t;
            const std::string text = record.text();
            if (!read_track(text, record.tag == kGdTrack || record.tag == kOldGdTrack, &t)) return fail("a record of a track cannot be understood: " + text);
            t.session = std::max<uint8_t>(session, 1);
            if (record.tag == kOldGdTrack) out->audio_little_endian = true;
            out->tracks.push_back(t);
        } else if (record.tag == record_tag("CHSE")) {
            uint32_t number = 0, first = 0;
            const std::string text = record.text();
            const Line line(text);
            if (!line.number("SESSION", true, &number) || number != uint32_t(session) + 1 || number > kMostTracks || !line.number("TRACK", false, &first)) return fail("a record of a session cannot be understood: " + text);
            session = uint8_t(number);
            if (first) sessions.push_back(first);
        } else if (record.tag == record_tag("CHCD")) table = &record;
        else if (record.tag == record_tag("DVD ")) dvd = true;
        else if (record.tag == record_tag("GDDD")) disk = true;
        else if (record.tag == record_tag("AVAV")) film = true;
    }

    uint64_t end = 0;                                              // frames that the tracks need
    if (!out->tracks.empty()) {
        std::stable_sort(out->tracks.begin(), out->tracks.end(), [](const TrackInfo& a, const TrackInfo& b) { return a.number < b.number; });
        for (size_t i = 0; i < out->tracks.size(); ++i) {
            TrackInfo& t = out->tracks[i];
            if (t.number != i + 1) return fail("the image has no record of track " + std::to_string(i + 1) + ", or two");
            if (t.gd_rom != out->tracks[0].gd_rom) return fail("the image has the records of a GD-ROM and of another disc");
            for (size_t s = 0; s < sessions.size(); ++s) if (sessions[s] <= t.number) t.session = uint8_t(s + 1);
            end = (end + kTrackStep - 1) / kTrackStep * kTrackStep;
            t.image_frame = uint32_t(end);
            end += t.frames;                                       // no overflow: 99 times 10 million
        }
    } else if (table) {
        if (!read_table(table->bytes, &out->tracks)) return fail("the table of the image's tracks is damaged");
        end = uint64_t(out->tracks.back().image_frame) + out->tracks.back().frames;
    } else if (dvd || (unit_bytes == kDvdBytes && !disk && !film)) {
        // A DVD, or an image that chdman made of a file with sectors of 2048 bytes without being told what it is.
        if (unit_bytes != kDvdBytes || logical_bytes % kDvdBytes || logical_bytes / kDvdBytes > 0xFFFFFFFF || logical_bytes == 0) return fail("the image of a DVD does not consist of sectors of 2048 bytes");
        TrackInfo t;
        t.mode = 2;
        t.sector_bytes = kDvdBytes;
        t.frames = out->frames = uint32_t(logical_bytes / kDvdBytes);
        out->dvd = true;
        out->tracks.push_back(t);
        return true;
    } else {
        return fail(disk ? "an image of a hard disk, not of a disc" : film ? "an image of a laser disc, which no console reads" : "the image does not say which tracks it has");
    }

    if (unit_bytes != kFrameBytes) return fail("the image has the tracks of a CD, and sectors of " + std::to_string(unit_bytes) + " bytes instead of 2448");
    const uint64_t frames = logical_bytes / kFrameBytes;
    if (frames > 0xFFFFFFFF || end > frames) return fail("the image is shorter than its tracks: " + std::to_string(frames) + " sectors of " + std::to_string(end));
    out->frames = uint32_t(frames);
    return true;
}

}  // namespace nue::legacy::chd
