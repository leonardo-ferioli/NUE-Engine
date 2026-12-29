// CloneCD's sheet: the table of contents of a disc as text in sections, beside an .img with every sector of 2352 bytes and a .sub with the subchannels.
#include "image/forms.hpp"
#include "image/paths.hpp"

#include <algorithm>
#include <map>

namespace nue::legacy::disc {
namespace {

std::string_view trim(std::string_view text) {
    constexpr std::string_view kSpace = " \t\r";
    const size_t begin = text.find_first_not_of(kSpace);
    if (begin == std::string_view::npos) return {};
    return text.substr(begin, text.find_last_not_of(kSpace) + 1 - begin);
}

// Decimal with or without a sign, or 0x and hexadecimal.
bool number(std::string_view text, int64_t* out) {
    const bool minus = !text.empty() && text[0] == '-';
    if (minus) text.remove_prefix(1);
    const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    if (hex) text.remove_prefix(2);
    if (text.empty() || text.size() > 10) return false;
    int64_t v = 0;
    for (const char c : text) {
        const int digit = c >= '0' && c <= '9' ? c - '0' : hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : hex && c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return false;
        v = v * (hex ? 16 : 10) + digit;
    }
    *out = minus ? -v : v;
    return true;
}

struct Point { int64_t number = -1, control = 0, first = -1; };    // an [Entry]: the number of a track, or a special one from A0 on
struct TrackSection { int64_t mode = -1, pause = -1, first = -1; };

}  // namespace

bool parse_ccd(std::string_view text, std::vector<CcdTrack>* tracks, std::string* error) {
    std::string section;
    int64_t section_number = 0, sessions = 1;
    bool known = false;
    std::map<int64_t, Point> points;
    std::map<int64_t, TrackSection> sections;
    for (uint32_t line = 1; !text.empty(); ++line) {
        const size_t end = std::min(text.find('\n'), text.size());
        const std::string_view here = trim(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
        if (here.empty() || here[0] == ';') continue;
        if (here[0] == '[') {
            const std::string_view name = trim(here.substr(1, here.find(']') - 1));
            const size_t space = name.find(' ');
            section = upper(std::string(name.substr(0, space)));
            section_number = 0;
            if (space != std::string_view::npos && !number(trim(name.substr(space)), &section_number)) section.clear();
            known = known || section == "CLONECD";
            continue;
        }
        const size_t equal = here.find('=');
        if (equal == std::string_view::npos) continue;
        const std::string key = upper(std::string(trim(here.substr(0, equal))));
        int64_t* to = nullptr;
        if (section == "DISC" && key == "SESSIONS") to = &sessions;
        if (section == "ENTRY") to = key == "POINT" ? &points[section_number].number : key == "CONTROL" ? &points[section_number].control : key == "PLBA" ? &points[section_number].first : nullptr;
        if (section == "TRACK") to = key == "MODE" ? &sections[section_number].mode : key == "INDEX 0" ? &sections[section_number].pause : key == "INDEX 1" ? &sections[section_number].first : nullptr;
        if (to && !number(trim(here.substr(equal + 1)), to)) {
            *error = "line " + std::to_string(line) + ": " + key + " is not a number";
            return false;
        }
    }
    if (!known) { *error = "it is not a sheet of CloneCD"; return false; }
    if (sessions > 1) { *error = "a disc of " + std::to_string(sessions) + " sessions, of which the image does not say how far apart they are"; return false; }
    std::map<int64_t, CcdTrack> found;
    for (const auto& [entry, point] : points) {
        if (point.number < 1 || point.number > 99) continue;       // A0 to A2: the first and the last track, and where the disc ends
        CcdTrack track;
        track.number = uint8_t(point.number);
        track.control = uint8_t(point.control & 15);
        const auto section_of = sections.find(point.number);
        const TrackSection more = section_of == sections.end() ? TrackSection{} : section_of->second;
        const int64_t first = more.first >= 0 ? more.first : point.first;
        if (first < 0 || first > 0x7FFFFFFF) { *error = "track " + std::to_string(point.number) + " does not say where it begins"; return false; }
        track.first = uint32_t(first);
        track.mode = more.mode >= 0 && more.mode <= 2 ? int(more.mode) : (track.control & 4) != 0 ? -1 : 0;
        track.has_pause = more.pause >= 0 && more.pause <= first;  // that of the first track lies before the image
        track.pause = track.has_pause ? uint32_t(more.pause) : 0;
        found[point.number] = track;
    }
    if (found.empty()) { *error = "it names no track"; return false; }
    tracks->clear();
    for (const auto& [n, track] : found) tracks->push_back(track);
    return true;
}

bool read_ccd(const std::string& path, const OpenOptions& options, Sheet* sheet, std::string* error) {
    std::vector<uint8_t> text;
    std::vector<CcdTrack> tracks;
    if (!read_small_file(path, 1 << 20, &text)) { *error = "it cannot be read, or is too long for a sheet"; return false; }
    if (!parse_ccd(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), &tracks, error)) return false;
    const std::string wanted = with_extension(name_of(path), ".img"), found = find_beside(folder_of(path), wanted);
    if (found.empty()) { *error = wanted + ", which has its sectors, is not beside it"; return false; }
    std::unique_ptr<Source> source = FileSource::open(found, options.read_ahead, error);
    if (!source) { *error = found + ": " + *error; return false; }
    for (const CcdTrack& t : tracks) {
        SheetTrack track;
        track.number = t.number;
        track.flags = uint8_t(t.control & 11);
        int mode = t.mode;
        if (mode < 0) {                                            // the sheets of version 2 leave it to the sector
            uint8_t header[kHeader];
            mode = source->read(uint64_t(t.first) * kRawBytes, header, sizeof header) && has_sync(header) && (header[15] & 3) == 1 ? 1 : 2;
        }
        track.form.kind = mode == 0 ? TrackKind::audio : mode == 1 ? TrackKind::mode1 : TrackKind::mode2;
        if (t.has_pause && t.pause < t.first) track.indexes.push_back({0, 0, t.pause});
        track.indexes.push_back({1, 0, t.first});
        sheet->tracks.push_back(std::move(track));
    }
    sheet->files.push_back({found, std::move(source)});
    return true;
}

}  // namespace nue::legacy::disc
