// Cue sheets: text with one command in a line. FILE names a file, TRACK begins a track, INDEX says where it is in the file, PREGAP and POSTGAP are silence that no file has.
#include "image/forms.hpp"
#include "image/paths.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::disc {
namespace {

constexpr std::string_view kSpace = " \t\r\v\f";

std::string_view trim(std::string_view text) {
    const size_t begin = text.find_first_not_of(kSpace);
    if (begin == std::string_view::npos) return {};
    return text.substr(begin, text.find_last_not_of(kSpace) + 1 - begin);
}

std::string_view take_word(std::string_view* line) {
    *line = trim(*line);
    const size_t end = std::min(line->find_first_of(kSpace), line->size());
    const std::string_view word = line->substr(0, end);
    line->remove_prefix(end);
    return word;
}

bool number(std::string_view text, uint32_t* out) {
    if (text.empty() || text.size() > 6) return false;
    *out = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        *out = *out * 10 + uint32_t(c - '0');
    }
    return true;
}

// "MM:SS:FF" in sectors. Images longer than a CD count more than 99 minutes.
bool time(std::string_view text, uint32_t* out) {
    const size_t first = text.find(':');
    const size_t second = first == std::string_view::npos ? first : text.find(':', first + 1);
    uint32_t m = 0, s = 0, f = 0;
    if (second == std::string_view::npos || !number(text.substr(0, first), &m) || !number(text.substr(first + 1, second - first - 1), &s) || !number(text.substr(second + 1), &f)) return false;
    if (s >= 60 || f >= 75 || m > 99999) return false;
    *out = (m * 60 + s) * 75 + f;
    return true;
}

struct TrackType { std::string_view name; TrackKind kind; uint16_t kept, stride; };
constexpr TrackType kTypes[] = {
    {"AUDIO", TrackKind::audio, 2352, 2352},      {"CDG", TrackKind::audio, 2352, 2448},      {"MODE1/2048", TrackKind::mode1, 2048, 2048}, {"MODE1/2352", TrackKind::mode1, 2352, 2352}, {"MODE2/2048", TrackKind::mode2, 2048, 2048},
    {"MODE2/2324", TrackKind::mode2, 2324, 2324}, {"MODE2/2336", TrackKind::mode2, 2336, 2336}, {"MODE2/2352", TrackKind::mode2, 2352, 2352}, {"CDI/2336", TrackKind::mode2, 2336, 2336},   {"CDI/2352", TrackKind::mode2, 2352, 2352},
};

class CueText {
public:
    CueText(Sheet* sheet, std::vector<bool>* wave) : sheet_(*sheet), wave_(*wave) {}
    bool line(std::string_view text);                              // false with `error`
    std::string error;
private:
    bool fail(const std::string& text) { error = text; return false; }
    bool file(std::string_view rest);
    bool track(std::string_view rest);
    bool index(std::string_view rest);
    bool gap(std::string_view rest, bool before);
    bool flags(std::string_view rest);
    bool remark(std::string_view rest);

    Sheet& sheet_;
    std::vector<bool>& wave_;
    bool swapped_ = false;                                         // of the file that was named last
};

bool CueText::line(std::string_view text) {
    const std::string word = upper(std::string(take_word(&text)));
    if (word.empty() || word[0] == ';') return true;
    if (word == "FILE") return file(trim(text));
    if (word == "TRACK") return track(text);
    if (word == "INDEX") return index(text);
    if (word == "PREGAP") return gap(text, true);
    if (word == "POSTGAP") return gap(text, false);
    if (word == "FLAGS") return flags(text);
    if (word == "REM") return remark(text);
    for (const char* name : {"CATALOG", "ISRC", "TITLE", "PERFORMER", "SONGWRITER", "CDTEXTFILE"}) if (word == name) return true;           // texts and codes, which no drive here is asked for
    nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "cue sheet: the command %s is not known and left out", word.c_str());
    return true;
}

// FILE "name" TYPE. Without the quotes the last word is the type.
bool CueText::file(std::string_view rest) {
    std::string_view name, type;
    if (!rest.empty() && rest[0] == '"') {
        const size_t end = rest.find('"', 1);
        if (end == std::string_view::npos) return fail("the name of the file has no end");
        name = rest.substr(1, end - 1);
        type = trim(rest.substr(end + 1));
    } else {
        const size_t space = rest.find_last_of(kSpace);
        if (space == std::string_view::npos) return fail("FILE needs a name and a type");
        name = trim(rest.substr(0, space));
        type = rest.substr(space + 1);
    }
    if (name.empty()) return fail("the file has no name");
    const std::string form = upper(std::string(type));
    const bool wave = form == "WAVE";
    if (!wave && form != "BINARY" && form != "MOTOROLA" && !form.empty()) return fail("a file of the type " + form + " is not read; BINARY, MOTOROLA and WAVE are");
    swapped_ = form == "MOTOROLA";
    sheet_.files.push_back({std::string(name), nullptr});
    wave_.push_back(wave);
    return true;
}

bool CueText::track(std::string_view rest) {
    uint32_t n = 0;
    if (!number(take_word(&rest), &n) || n < 1 || n > 99) return fail("a track has a number from 1 to 99");
    const std::string wanted = upper(std::string(take_word(&rest)));
    for (const TrackType& type : kTypes) {
        if (type.name != wanted) continue;
        SheetTrack t;
        t.number = uint8_t(n);
        t.form = {type.kind, type.kept, type.stride, swapped_};
        sheet_.tracks.push_back(std::move(t));
        return true;
    }
    return fail("a track of the type \"" + wanted + "\" is not known");
}

bool CueText::index(std::string_view rest) {
    uint32_t n = 0, frame = 0;
    if (!number(take_word(&rest), &n) || n > 99 || !time(take_word(&rest), &frame)) return fail("INDEX needs a number and a time of minutes, seconds and frames");
    if (sheet_.tracks.empty()) return fail("INDEX before the first TRACK");
    if (sheet_.files.empty()) return fail("INDEX before the first FILE");
    SheetTrack& t = sheet_.tracks.back();
    // A track that was named before its file has the byte order of the file that its samples are in.
    if (n == 1) t.form.swapped = swapped_;
    t.indexes.push_back({uint8_t(n), uint32_t(sheet_.files.size() - 1), frame});
    return true;
}

bool CueText::gap(std::string_view rest, bool before) {
    uint32_t frames = 0;
    if (!time(take_word(&rest), &frames)) return fail("a gap needs a time of minutes, seconds and frames");
    if (sheet_.tracks.empty()) return fail("a gap before the first TRACK");
    (before ? sheet_.tracks.back().pregap : sheet_.tracks.back().postgap) = frames;
    return true;
}

bool CueText::flags(std::string_view rest) {
    if (sheet_.tracks.empty()) return fail("FLAGS before the first TRACK");
    uint8_t& flags = sheet_.tracks.back().flags;
    for (;;) {
        const std::string word = upper(std::string(take_word(&rest)));
        if (word.empty()) return true;
        if (word == "PRE") flags |= 1;
        else if (word == "DCP") flags |= 2;
        else if (word == "4CH") flags |= 8;
        else if (word != "SCMS" && word != "DATA") nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "cue sheet: the flag %s is not known and left out", word.c_str());
    }
}

// Remarks mean nothing, but for two that tools write: where a session begins, and the areas of a GD-ROM.
bool CueText::remark(std::string_view rest) {
    const std::string first = upper(std::string(take_word(&rest))), second = upper(std::string(take_word(&rest)));
    uint32_t session = 0;
    if (first == "SESSION" && number(second, &session) && session == 2)
        nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "cue sheet: the disc has several sessions. What lies between them is in no file, and their tracks follow each other here");
    if (first == "HIGH-DENSITY" && second == "AREA") return fail("the sheet of a GD-ROM, whose second area begins at a fixed place: it is not one disc of sectors that follow each other");
    return true;
}

// A sheet written elsewhere names its files with the paths of that machine.
std::string find_file(const std::string& sheet_path, std::string name, bool only_one) {
    std::replace(name.begin(), name.end(), '\\', '/');
    const std::string folder = folder_of(sheet_path);
    if (const size_t slash = name.rfind('/'); slash != std::string::npos) {
        const std::string into = name.substr(0, slash + 1), last = name.substr(slash + 1);
        const bool whole = name[0] == '/' || name.find(':') != std::string::npos;
        if (std::string found = find_beside(whole ? into : folder + into, last); !found.empty()) return found;
        name = last;
    }
    if (std::string found = find_beside(folder, name); !found.empty()) return found;
    if (!only_one) return {};
    for (const char* extension : {".bin", ".img", ".iso"}) if (std::string found = find_beside(folder, with_extension(name_of(sheet_path), extension)); !found.empty()) return found;         // renamed, the sheet was not changed
    return {};
}

// The samples of a WAVE file: 16 bits, two channels, 44100 of them in a second, as on the disc.
std::unique_ptr<Source> open_wave(std::unique_ptr<Source> file, std::string* error) {
    uint8_t head[12];
    if (!file->read(0, head, sizeof head) || std::memcmp(head, "RIFF", 4) != 0 || std::memcmp(head + 8, "WAVE", 4) != 0) { *error = "it is not a WAVE file"; return nullptr; }
    bool right = false;
    for (uint64_t at = 12; at + 8 <= file->size();) {
        uint8_t chunk[8];
        if (!file->read(at, chunk, sizeof chunk)) break;
        const uint64_t size = little32(chunk + 4), begin = at + 8;
        if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
            uint8_t format[16];
            if (!file->read(begin, format, sizeof format)) break;
            const uint32_t kind = little16(format);
            right = (kind == 1 || kind == 0xFFFE) && little16(format + 2) == 2 && little32(format + 4) == 44100 && little16(format + 14) == 16;
        }
        if (std::memcmp(chunk, "data", 4) == 0) {
            if (!right) break;
            const uint64_t left = file->size() - begin;            // some programs leave the size open
            return std::make_unique<PartSource>(std::move(file), begin, std::min(size, left));
        }
        at = begin + size + (size & 1);
    }
    *error = "its sound is not of 44100 samples a second with 16 bits and two channels";
    return nullptr;
}

}  // namespace

bool parse_cue(std::string_view text, Sheet* sheet, std::vector<bool>* wave, std::string* error) {
    if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
    CueText sheet_text(sheet, wave);
    for (uint32_t line = 1; !text.empty(); ++line) {
        const size_t end = std::min(text.find('\n'), text.size());
        if (!sheet_text.line(text.substr(0, end))) {
            *error = "line " + std::to_string(line) + ": " + sheet_text.error;
            return false;
        }
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    if (!sheet->tracks.empty()) return true;
    *error = "it is not a cue sheet: it names no track";
    return false;
}

bool read_cue(const std::string& path, const OpenOptions& options, Sheet* sheet, std::string* error) {
    std::vector<uint8_t> text;
    std::vector<bool> wave;
    if (!read_small_file(path, 1 << 20, &text)) { *error = "it cannot be read, or is too long for a cue sheet"; return false; }
    if (!parse_cue(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), sheet, &wave, error)) return false;
    for (size_t i = 0; i < sheet->files.size(); ++i) {
        SheetFile& file = sheet->files[i];
        const std::string found = find_file(path, file.name, sheet->files.size() == 1);
        if (found.empty()) { *error = file.name + ", which it names, is not there"; return false; }
        std::unique_ptr<Source> source = FileSource::open(found, options.read_ahead, error);
        if (source && wave[i]) source = open_wave(std::move(source), error);
        if (!source) { *error = found + ": " + *error; return false; }
        file = {found, std::move(source)};
    }
    // A first track of data begins at sector 0. What its file has before that is the two seconds that every disc begins with.
    const SheetTrack& first = sheet->tracks[0];
    if (first.form.kind == TrackKind::audio || first.indexes.empty() || first.indexes[0].file != 0) return true;
    if (first.form.kept == kRawBytes) sheet->lead_in = stored_lead_in(*sheet->files[0].source, first.form.stride);
    else for (const SheetIndex& index : first.indexes) if (index.number == 1 && index.file == 0 && index.frame == kLeadIn) sheet->lead_in = kLeadIn;
    return true;
}

}  // namespace nue::legacy::disc
