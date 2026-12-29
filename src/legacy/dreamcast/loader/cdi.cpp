// CDI: the image of a CD-R as DiscJuggler writes it. The sectors of all tracks one after the other from the start of the file, each track with its pause, and behind them a description that the last eight bytes lead to.
// The format was never published; this is written from the readers of Deecy, BlueStingerRecomp and HeadHunterRecomp and from what flycast does with it. They agree but where it is said below.
#include "sheet.hpp"

#include "sector.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast {
namespace {

constexpr uint32_t kVersion2 = 0x80000004, kVersion3 = 0x80000005, kVersion35 = 0x80000006;        // the last one is version 4's as well
constexpr uint8_t kTrackMark[20] = {0, 0, 1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF};

// Reads the description and remembers when it ended too early.
class Words {
public:
    explicit Words(const std::vector<uint8_t>& bytes) : bytes_(bytes) {}
    uint32_t word() { return number(4); }
    uint32_t half() { return number(2); }
    uint32_t byte() { return number(1); }
    void skip(size_t count) { take(count); }
    bool mark() { const uint8_t* at = take(sizeof kTrackMark); return at && !std::memcmp(at, kTrackMark, sizeof kTrackMark); }
    bool whole() const { return whole_; }
private:
    const uint8_t* take(size_t count) {
        if (count > bytes_.size() - at_) { whole_ = false; at_ = bytes_.size(); return nullptr; }
        at_ += count;
        return bytes_.data() + (at_ - count);
    }
    uint32_t number(size_t count) {
        const uint8_t* from = take(count);
        uint32_t v = 0;
        for (size_t i = 0; from && i < count; ++i) v |= uint32_t(from[i]) << (8 * i);
        return v;
    }
    const std::vector<uint8_t>& bytes_;
    size_t at_ = 0;
    bool whole_ = true;
};

// How to read what the readers do not agree about.
struct Reading {
    size_t tail;                                                   // bytes between a track's kind of sector and the next track. In version 2 most readers have 29 and one 38
    bool ends_with_mark;                                           // behind the last session follow a count of 0 and one more mark: one reader wants to see them, the others do not look. They tell a wrong tail
};

bool read_description(const std::vector<uint8_t>& bytes, uint32_t version, const Reading& how, std::vector<TrackImage>* tracks, std::string* error) {
    const auto fail = [&](const std::string& message) { *error = message; return false; };
    Words in(bytes);
    const uint32_t sessions = in.half();
    if (!sessions || sessions > 99) return fail("the description of the image says " + std::to_string(sessions) + " sessions");
    for (uint32_t session = 1; session <= sessions; ++session) {
        const uint32_t count = in.half();
        if (count > 99 || (!count && session < sessions)) return fail("the description of session " + std::to_string(session) + " is damaged");
        for (uint32_t i = 0; i < count; ++i) {
            const std::string name = "track " + std::to_string(tracks->size() + 1);
            if (in.word()) in.skip(8);
            if (!in.mark()) return fail("the description of " + name + " is not where it should be");
            in.skip(4);
            in.skip(in.byte());                                    // the file it was made from
            in.skip(19);
            if (in.word() == 0x80000000) in.skip(8);
            in.skip(2);
            TrackImage t;
            t.before = in.word();
            const uint32_t length = in.word();
            in.skip(6);
            const uint32_t mode = in.word();
            in.skip(4 + 4 + 4);                                    // the session's and the track's numbers: the order says them too
            const uint32_t start = in.word();
            t.sectors = in.word();
            in.skip(16);
            const uint32_t size = in.word();
            in.skip(how.tail);
            if (version != kVersion2 && in.word() == UINT32_MAX) in.skip(78);
            if (!in.whole()) return fail("the description of " + name + " is cut off");
            if (mode > 2) return fail(name + " has sectors of mode " + std::to_string(mode));
            if (size > 2 && size != 4) return fail(name + " has sectors of a kind (" + std::to_string(size) + ") that is not known");
            constexpr uint32_t kSizes[] = {2048, 2336, kRawBytes, 0, kLargestSector};
            t.sector_bytes = kSizes[size];
            t.audio = mode == 0;
            t.mode = uint8_t(mode);
            t.session = uint8_t(session);
            if (uint64_t(t.before) + length != t.sectors || start > 1'000'000 || t.before > 1'000'000) return fail("the lengths of " + name + " do not fit together");
            t.first = start + t.before;                            // `start` is the frame address of the pause: 0 for the first track of a disc
            tracks->push_back(std::move(t));
        }
        in.skip(version == kVersion2 ? 12 : 13);                   // kind of session, and where it begins
        if (!in.whole()) return fail("the description of session " + std::to_string(session) + " is cut off");
    }
    if (!how.ends_with_mark) return true;
    const bool ends = in.half() == 0;
    if (in.word()) in.skip(8);
    return (in.mark() && ends) || fail("the description of the image does not end where it should");
}

}  // namespace

std::unique_ptr<GdDisc> read_cdi(const Opened& file, std::string* error) {
    const auto fail = [&](const std::string& message) { *error = message; return nullptr; };
    constexpr uint64_t kLongest = 1 << 20;                         // of the description: about 200 bytes for each track
    uint8_t end[8];
    const uint64_t size = file->size();
    if (size < 8 || !file->read(size - 8, end, 8)) return fail("the file is too short for an image");
    const uint32_t version = uint32_t(end[0]) | uint32_t(end[1]) << 8 | uint32_t(end[2]) << 16 | uint32_t(end[3]) << 24;
    const uint32_t place = uint32_t(end[4]) | uint32_t(end[5]) << 8 | uint32_t(end[6]) << 16 | uint32_t(end[7]) << 24;
    if (version < kVersion2 || version > kVersion35) return fail("the last bytes of the file are not those of a .cdi: it is cut off, or is something else");

    // Where the description is: from the start of the file, or, in the last version, from its end. One reader counts version 3 from the end as well: what does not make sense one way is tried the other way.
    std::string first_error;
    for (const bool from_end : {version == kVersion35, version == kVersion3}) {
        if (place > size - 8 || place < 8) break;
        const uint64_t at = from_end ? size - place : place;
        if (size - at > kLongest) { if (first_error.empty()) first_error = "the description of the image is not where the file says"; continue; }
        std::vector<uint8_t> bytes(size_t(size - at));
        if (!file->read(at, bytes.data(), bytes.size())) return fail("the file cannot be read");
        const std::vector<Reading> readings = version == kVersion2 ? std::vector<Reading>{{29, true}, {38, true}, {29, false}, {38, false}} : std::vector<Reading>{{34, true}, {34, false}};
        for (const Reading& how : readings) {
            std::vector<TrackImage> tracks;
            std::string wrong;
            if (!read_description(bytes, version, how, &tracks, &wrong)) {
                if (first_error.empty()) first_error = wrong;
                continue;
            }
            uint64_t offset = 0;
            for (TrackImage& t : tracks) {
                t.data = sectors_of(file, offset, t.sector_bytes);
                offset += uint64_t(t.sectors) * t.sector_bytes;
            }
            if (offset > at) return fail("the tracks are longer than the file: it is damaged, or was put together by something else");
            return disc_from_tracks(std::move(tracks), false, error);
        }
    }
    return fail(first_error.empty() ? "the description of the image is not where the file says" : first_error);
}

}  // namespace nue::legacy::dreamcast
