// GDI: the number of tracks in the first line, then one for each: number, logical block where it begins, control (4 data, 0 audio), bytes per sector, file, and where in the file it begins. Names may be in quotes, or
// have spaces without them. Two tracks may share a file.
#include "sheet.hpp"

#include "sector.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast {

std::unique_ptr<GdDisc> read_gdi(const Opened& file, const std::filesystem::path& path, std::string* error) {
    const auto fail = [&](const std::string& message) { *error = message; return nullptr; };
    std::vector<std::string> lines;
    if (!read_lines(*file, &lines)) return fail("this is not the text of a .gdi");
    lines.erase(std::remove_if(lines.begin(), lines.end(), [](const std::string& line) { return words_of(line).empty(); }), lines.end());
    uint64_t count = 0;
    if (lines.empty() || !number_of(words_of(lines[0])[0], &count) || !count || count > 99) return fail("the first line is not a number of tracks");
    if (lines.size() < count + 1) return fail("the first line says " + std::to_string(count) + " tracks and there are " + std::to_string(lines.size() - 1));

    struct Line { std::string name; uint64_t offset; std::shared_ptr<ByteSource> file; };
    std::vector<Line> files;
    std::vector<TrackImage> tracks;
    for (size_t i = 1; i <= count; ++i) {
        std::vector<std::string> words = words_of(lines[i]);
        const std::string where = "line " + std::to_string(i + 1);
        uint64_t number = 0, block = 0, control = 0, bytes = 0, offset = 0;
        if (words.size() < 5 || !number_of(words[0], &number) || !number_of(words[1], &block) || !number_of(words[2], &control) || !number_of(words[3], &bytes)) return fail(where + " is not a track");
        if (words.size() > 5 && number_of(words.back(), &offset)) words.pop_back();
        std::string name = words[4];
        for (size_t k = 5; k < words.size(); ++k) name += " " + words[k];
        if (!number || number > 99 || block > 1'000'000 || control > 15 || bytes > 0xFFFF || !known_sector_bytes(uint32_t(bytes))) return fail(where + " has a number that no track has");
        std::shared_ptr<ByteSource> from;
        for (const Line& other : files) if (other.name == name) from = other.file;
        if (!from) from = find_beside(path, name);
        if (!from) return fail("the file of track " + std::to_string(number) + " is not there: " + name);
        if (offset >= from->size()) return fail("track " + std::to_string(number) + " begins behind the end of " + name);
        TrackImage t;
        t.number = uint8_t(number);
        t.first = uint32_t(block) + disc::kLeadIn;
        t.audio = (control & 4) == 0;
        t.sector_bytes = uint32_t(bytes);
        t.session = t.first >= kHighDensityFad ? 2 : 1;
        files.push_back({name, offset, from});
        tracks.push_back(std::move(t));
    }
    for (size_t i = 0; i < tracks.size(); ++i) {
        uint64_t end = files[i].file->size();
        for (const Line& other : files) if (other.file == files[i].file && other.offset > files[i].offset) end = std::min(end, other.offset);
        const uint64_t sectors = (end - files[i].offset) / tracks[i].sector_bytes;
        tracks[i].sectors = uint32_t(std::min<uint64_t>(sectors, UINT32_MAX));
        tracks[i].data = sectors_of(files[i].file, files[i].offset, tracks[i].sector_bytes);
    }
    return disc_from_tracks(std::move(tracks), true, error);
}

}  // namespace nue::legacy::dreamcast
