// From a sheet to the sectors of the disc.
#include "image/sheet.hpp"

#include <algorithm>

namespace nue::legacy::disc {
namespace {

constexpr int64_t kMostSectors = 0xFFFFFFFFll - kLeadIn;           // so that numbers and times stay inside 32 bits

class Layout {
public:
    Layout(const Sheet& sheet, std::vector<Stretch>* out) : sheet_(sheet), out_(*out), at_(-int64_t(sheet.lead_in)) {}
    bool run(std::vector<Track>* tracks, std::string* error);
private:
    bool fail(const std::string& text) { error_ = text; return false; }
    bool add_track(uint32_t t, Track* out);
    bool add_index(uint32_t t, size_t i);
    bool add(uint32_t t, uint8_t index, int32_t file, uint64_t sectors);
    const SheetIndex* after(uint32_t t, size_t i) const;

    const Sheet& sheet_;
    std::vector<Stretch>& out_;
    std::string error_;
    int64_t at_;                                                   // on the disc
    int32_t file_ = -1;                                            // the file that is being gone through, and how far
    uint32_t frame_ = 0;
    uint64_t offset_ = 0;
    uint64_t stored_ = 0;                                          // sectors of all files so far
};

bool Layout::run(std::vector<Track>* tracks, std::string* error) {
    out_.clear();
    tracks->clear();
    for (uint32_t t = 0; t < sheet_.tracks.size(); ++t) {
        Track track;
        if (!add_track(t, &track)) {
            *error = "track " + std::to_string(sheet_.tracks[t].number) + ": " + error_;
            return false;
        }
        tracks->push_back(track);
    }
    if (!tracks->empty()) return true;
    *error = "it names no track";
    return false;
}

bool Layout::add_track(uint32_t t, Track* out) {
    const SheetTrack& track = sheet_.tracks[t];
    if (t && track.number <= sheet_.tracks[t - 1].number) return fail("the numbers of the tracks do not rise");
    // Two seconds before the first track are on every disc and lie before sector 0. A sheet may name them.
    const uint32_t gap = t ? track.pregap : track.pregap > kLeadIn ? track.pregap - kLeadIn : 0;
    if (gap && !add(t, 0, -1, gap)) return false;
    bool begun = false;
    for (size_t i = 0; i < track.indexes.size(); ++i) {
        const SheetIndex& index = track.indexes[i];
        const uint32_t wanted = i ? track.indexes[i - 1].number + 1u : index.number == 0 ? 0u : 1u;
        if (index.number != wanted) return fail("index " + std::to_string(index.number) + " stands where " + std::to_string(wanted) + " belongs");
        if (index.file >= sheet_.files.size()) return fail("no file is named before its index");
        if (int32_t(index.file) != file_) {
            file_ = int32_t(index.file);
            frame_ = 0;
            offset_ = 0;
            // What a file has before the first index that names a place in it is the pause of that track.
            if (index.frame && !add(t, 0, file_, index.frame)) return false;
        }
        if (index.number == 1) {
            begun = true;
            out->first = uint32_t(std::max<int64_t>(at_, 0));
        }
        if (!add_index(t, i)) return false;
    }
    if (!begun) return fail("it has no index 1");
    if (track.postgap && !add(t, track.indexes.back().number, -1, track.postgap)) return false;
    if (at_ <= int64_t(out->first)) return fail("it has no sectors");
    out->number = track.number;
    out->kind = track.form.kind;
    out->sectors = uint32_t(at_ - int64_t(out->first));
    return true;
}

const SheetIndex* Layout::after(uint32_t t, size_t i) const {
    if (i + 1 < sheet_.tracks[t].indexes.size()) return &sheet_.tracks[t].indexes[i + 1];
    if (t + 1 < sheet_.tracks.size() && !sheet_.tracks[t + 1].indexes.empty()) return &sheet_.tracks[t + 1].indexes[0];
    return nullptr;
}

// The sectors from an index to the next one, or to the end of the file.
bool Layout::add_index(uint32_t t, size_t i) {
    const SheetTrack& track = sheet_.tracks[t];
    const SheetIndex& index = track.indexes[i];
    const SheetFile& file = sheet_.files[index.file];
    if (index.frame != frame_) return fail("index " + std::to_string(index.number) + " lies before the one that comes first");
    if (offset_ > file.source->size()) return fail("index " + std::to_string(index.number) + " lies behind the end of " + file.name);
    const uint64_t left = (file.source->size() - offset_ + track.form.stride - 1) / track.form.stride;
    uint64_t sectors = left;
    if (const SheetIndex* next = after(t, i); next && next->file == index.file) {
        if (next->frame < index.frame) return fail("what follows index " + std::to_string(index.number) + " in " + file.name + " lies before it");
        sectors = next->frame - index.frame;
        if (sectors > left) return fail("it does not end in " + file.name + ", which has " + std::to_string(left) + " sectors from its index " + std::to_string(index.number) + " on");
    }
    return add(t, index.number, file_, sectors);
}

bool Layout::add(uint32_t t, uint8_t index, int32_t file, uint64_t sectors) {
    if (sectors > uint64_t(kMostSectors) || at_ + int64_t(sectors) > kMostSectors) return fail("it is longer than a disc can be");
    const uint32_t stride = sheet_.tracks[t].form.stride;
    const int64_t before = at_ < 0 ? std::min<int64_t>(-at_, int64_t(sectors)) : 0;              // these lie before sector 0
    Stretch s;
    s.first = uint32_t(at_ + before);
    s.sectors = uint32_t(int64_t(sectors) - before);
    s.track = t;
    s.index = index;
    s.file = file;
    s.offset = file < 0 ? 0 : offset_ + uint64_t(before) * stride;
    s.stored = uint32_t(stored_ + uint64_t(before));
    if (s.sectors) out_.push_back(s);
    at_ += int64_t(sectors);
    if (file < 0) return true;
    offset_ += sectors * stride;
    frame_ += uint32_t(sectors);
    stored_ += sectors;
    return true;
}

}  // namespace

bool lay_out(const Sheet& sheet, std::vector<Stretch>* stretches, std::vector<Track>* tracks, std::string* error) { return Layout(sheet, stretches).run(tracks, error); }

uint32_t stored_lead_in(Source& source, uint32_t stride) {
    uint8_t header[kHeader];
    if (!source.read(0, header, sizeof header)) return 0;
    const int32_t time = time_of_header(header);
    if (time < 0 || time >= int32_t(kLeadIn)) return 0;
    // Tools have written images with no times at all in the headers: the sector that would be 0 has to say 0:02:00.
    const uint32_t before = kLeadIn - uint32_t(time);
    if (!source.read(uint64_t(before) * stride, header, sizeof header) || time_of_header(header) != int32_t(kLeadIn)) return 0;
    return before;
}

}  // namespace nue::legacy::disc
