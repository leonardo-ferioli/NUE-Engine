// CUE: a sheet of text over one file or one for each track. What it says about GD-ROMs and about sessions stands in comments, which the programs that make such sheets agree on:
//   REM SINGLE-DENSITY AREA, REM HIGH-DENSITY AREA        the tracks below lie in that area of a GD-ROM
//   REM SESSION 02                                        the tracks below are in that session of a CD
//   REM LEAD-OUT mm:ss:ff, REM LEAD-IN, REM PREGAP        between two sessions. With a file for each track they are lengths. When both sessions are in one file, LEAD-OUT is where in that file the first one ends, and what
//                                                         lies between them on the disc is in the file too; but not in one called .img, whose times count what the file leaves out
#include "sheet.hpp"

#include "sector.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast {
namespace {

struct SheetFile {
    std::string name;
    std::shared_ptr<ByteSource> bytes;
    uint64_t begin = 0, end = 0;                                   // of the sectors in it
    bool high_byte_first = false, leaves_gaps_out = false;
};
struct SheetTrack {
    TrackImage image;
    size_t file = 0;
    uint32_t pause = 0, begin = 0;                                 // indexes 0 and 1, in frames of the file
    bool has_pause = false, has_begin = false;
    uint32_t lead_in = 0, lead_pause = 0;                          // LEAD-IN and PREGAP of its session, in front of it
    uint32_t lead_out = 0;                                         // LEAD-OUT, behind it; 0: the sheet has none
};

uint32_t word(const uint8_t* at) { return uint32_t(at[0]) | uint32_t(at[1]) << 8 | uint32_t(at[2]) << 16 | uint32_t(at[3]) << 24; }

// Where the samples of a WAVE file are. Only what a CD has: 44100 Hz, two channels, 16 bits.
bool wave_samples(SheetFile* file) {
    uint8_t head[12], chunk[8], format[16] = {};
    if (!file->bytes->read(0, head, 12) || std::memcmp(head, "RIFF", 4) || std::memcmp(head + 8, "WAVE", 4)) return false;
    bool right = false;
    uint64_t at = 12;
    for (int chunks = 0; chunks < 100 && file->bytes->read(at, chunk, 8); ++chunks, at += 8 + uint64_t(word(chunk + 4)) + (word(chunk + 4) & 1)) {
        if (!std::memcmp(chunk, "fmt ", 4)) right = file->bytes->read(at + 8, format, 16) && (format[0] == 1 || format[0] == 0xFE) && format[2] == 2 && word(format + 4) == 44100 && format[14] == 16;
        if (std::memcmp(chunk, "data", 4)) continue;
        file->begin = at + 8;
        file->end = std::min(file->bytes->size(), at + 8 + word(chunk + 4));
        return right;
    }
    return false;
}

bool track_type(const std::string& type, TrackImage* t) {
    uint64_t bytes = kRawBytes;
    const size_t slash = type.find('/');
    const std::string kind = type.substr(0, slash);
    if (slash != std::string::npos && !number_of(type.substr(slash + 1), &bytes)) return false;
    if (kind == "CDG") bytes = kLargestSector;
    if (bytes > 0xFFFF || !known_sector_bytes(uint32_t(bytes))) return false;
    t->sector_bytes = uint32_t(bytes);
    t->audio = kind == "AUDIO" || kind == "CDG";
    t->mode = kind == "MODE1" ? 1 : 2;
    return t->audio || kind == "MODE1" || kind == "MODE2" || kind == "CDI";
}

}  // namespace

std::unique_ptr<GdDisc> read_cue(const Opened& file, const std::filesystem::path& path, std::string* error) {
    const auto fail = [&](const std::string& message) { *error = message; return nullptr; };
    std::vector<std::string> lines;
    if (!read_lines(*file, &lines)) return fail("this is not the text of a .cue");

    std::vector<SheetFile> files;
    std::vector<SheetTrack> tracks;
    bool gd_rom = false;
    uint8_t session = 0;                                           // 0: the sheet has not said any
    uint32_t lead_in = 0, lead_pause = 0;                          // said for the next track
    for (size_t i = 0; i < lines.size(); ++i) {
        std::vector<std::string> words = words_of(lines[i]);
        if (words.empty()) continue;
        const std::string where = "line " + std::to_string(i + 1);
        const std::string what = upper(words[0]);
        SheetTrack* track = tracks.empty() ? nullptr : &tracks.back();
        uint32_t frames = 0;
        uint64_t number = 0;
        if (what == "FILE") {
            if (words.size() < 3) return fail(where + " names no file, or not what kind it is");
            SheetFile f;
            f.name = words[1];
            for (size_t k = 2; k + 1 < words.size(); ++k) f.name += " " + words[k];
            const std::string kind = upper(words.back()), name = upper(f.name);
            f.bytes = find_beside(path, f.name);
            if (!f.bytes) return fail("the file is not there: " + f.name);
            f.end = f.bytes->size();
            f.high_byte_first = kind == "MOTOROLA";
            f.leaves_gaps_out = name.size() > 4 && name.compare(name.size() - 4, 4, ".IMG") == 0;
            if (kind == "WAVE") {
                if (!wave_samples(&f)) return fail(f.name + " is no WAVE file with the sound of a CD: 44100 Hz, two channels, 16 bits");
            } else if (kind != "BINARY" && kind != "MOTOROLA") return fail(where + ": files of the kind " + words.back() + " are not read");
            files.push_back(std::move(f));
        } else if (what == "TRACK") {
            SheetTrack t;
            if (files.empty()) return fail(where + " has a track before any file");
            if (words.size() < 3 || !number_of(words[1], &number) || !number || number > 99) return fail(where + " is not a track");
            if (!track_type(upper(words[2]), &t.image)) return fail(where + ": tracks of the type " + words[2] + " are not read");
            t.file = files.size() - 1;
            t.image.number = uint8_t(number);
            t.image.session = session;
            t.image.high_byte_first = files.back().high_byte_first;
            t.lead_in = lead_in;
            t.lead_pause = lead_pause;
            lead_in = lead_pause = 0;
            tracks.push_back(std::move(t));
        } else if (what == "INDEX") {
            if (!track || words.size() < 3 || !number_of(words[1], &number) || !time_of(words[2], &frames)) return fail(where + " is not a place in a track");
            if (number == 0) { track->pause = frames; track->has_pause = true; }
            if (number == 1) { track->begin = frames; track->has_begin = true; }
        } else if (what == "PREGAP" || what == "POSTGAP") {
            if (!track || words.size() < 2 || !time_of(words[1], &frames)) return fail(where + " is not a length");
            (what == "PREGAP" ? track->image.gap : track->image.after) += frames;
        } else if (what == "REM" && words.size() >= 2) {
            const std::string about = upper(words[1]);
            if (about == "SINGLE-DENSITY") { gd_rom = true; session = 1; }
            else if (about == "HIGH-DENSITY") { gd_rom = true; session = 2; }
            else if (about == "SESSION" && !gd_rom && words.size() >= 3 && number_of(words[2], &number) && number && number < 100) session = uint8_t(number);
            else if (words.size() >= 3 && time_of(words[2], &frames)) {
                if (about == "LEAD-OUT" && track) track->lead_out = frames;
                if (about == "LEAD-IN") lead_in = frames;
                if (about == "PREGAP") lead_pause = frames;
            }
        }
        // CATALOG, FLAGS, ISRC, TITLE, PERFORMER, SONGWRITER, CDTEXTFILE and the other comments say nothing that the console could read
    }
    if (tracks.empty()) return fail("the sheet has no tracks");
    for (const SheetTrack& t : tracks) if (!t.has_begin) return fail("track " + std::to_string(t.image.number) + " has no INDEX 01");

    // Where in its file each track is. Times count the sectors of the file, whatever their size.
    uint64_t at = 0;
    for (size_t i = 0; i < tracks.size(); ++i) {
        SheetTrack& t = tracks[i];
        TrackImage& image = t.image;
        const SheetFile& f = files[t.file];
        const std::string name = "track " + std::to_string(image.number);
        const bool alone = !i || tracks[i - 1].file != t.file, last = i + 1 == tracks.size() || tracks[i + 1].file != t.file;
        if (!t.has_pause || alone) t.pause = alone ? 0 : t.begin;  // what a file has before its first track is before that track
        if (t.pause > t.begin) return fail(name + " begins before its pause");
        if (alone) at = f.begin;
        uint64_t end = f.end;
        if (!last) {
            const SheetTrack& next = tracks[i + 1];
            const uint32_t next_begin = next.has_pause ? next.pause : next.begin;
            if (next_begin <= t.pause) return fail("track " + std::to_string(next.image.number) + " begins before " + name);
            end = at + uint64_t(next_begin - t.pause) * image.sector_bytes;
            if (t.lead_out > t.begin && t.lead_out <= next_begin) {              // a place in the file
                tracks[i + 1].image.gap = next_begin - t.lead_out;
                image.sectors = t.lead_out - t.pause;
                if (f.leaves_gaps_out) end = at + uint64_t(image.sectors) * image.sector_bytes;
            }
        }
        if (alone && i) {                                          // behind another file: what the comments say are lengths, and what they do not say is as on any disc
            const uint32_t lead_out = tracks[i - 1].lead_out;
            if (lead_out || t.lead_in || t.lead_pause) image.gap += (lead_out ? lead_out : tracks[i - 1].image.session <= 1 ? 6750 : 2250) + (t.lead_in ? t.lead_in : 4500) + (t.begin ? 0 : t.lead_pause ? t.lead_pause : disc::kLeadIn);
        }
        if (at >= f.end) return fail(name + " begins behind the end of " + f.name);
        const uint64_t there = (std::min(end, f.end) - at) / image.sector_bytes;
        image.sectors = uint32_t(std::min<uint64_t>(image.sectors ? image.sectors : UINT32_MAX, there));
        image.before = t.begin - t.pause;
        image.data = sectors_of(f.bytes, at, image.sector_bytes);
        at = end;
    }
    std::vector<TrackImage> images;
    for (SheetTrack& t : tracks) images.push_back(std::move(t.image));
    return disc_from_tracks(std::move(images), gd_rom, error);
}

}  // namespace nue::legacy::dreamcast
