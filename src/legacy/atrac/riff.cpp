// .at3 files: RIFF files with either codec. `fmt ` says what the frames are, `fact` how long the sound is and how much the encoder put in front of it, `smpl` where it loops, and `data`
// has the frames. A game may hold only the beginning of a file and read the rest while it plays, so only the chunks before the frames have to be there.
#include "nue_legacy/atrac/atrac.hpp"
#include <algorithm>
#include <array>
#include <utility>

namespace nue::legacy::atrac {
namespace {
constexpr uint32_t tag(const char (&name)[5]) {
    return static_cast<uint8_t>(name[0]) | static_cast<uint32_t>(static_cast<uint8_t>(name[1])) << 8 | static_cast<uint32_t>(static_cast<uint8_t>(name[2])) << 16 |
           static_cast<uint32_t>(static_cast<uint8_t>(name[3])) << 24;
}
uint32_t read16(std::span<const uint8_t> from, size_t at) { return static_cast<uint32_t>(from[at]) | static_cast<uint32_t>(from[at + 1]) << 8; }
uint32_t read32(std::span<const uint8_t> from, size_t at) { return read16(from, at) | read16(from, at + 2) << 16; }

constexpr uint32_t kTagAtrac3 = 0x0270, kTagExtensible = 0xFFFE;
// The identifier that an extensible `fmt ` has for ATRAC3plus: E923AABF-CB58-4471-A119-FFFA01E4CE62.
constexpr std::array<uint8_t, 16> kAtrac3plus = {0xBF, 0xAA, 0x23, 0xE9, 0x58, 0xCB, 0x71, 0x44, 0xA1, 0x19, 0xFF, 0xFA, 0x01, 0xE4, 0xCE, 0x62};

// What each decoder is late by, on top of what the encoder put in front of the sound.
constexpr uint32_t kLateAtrac3 = 69, kLateAtrac3plus = 368;

bool refuse(std::string* error, std::string reason) {
    if (error) *error = "at3: " + std::move(reason);
    return false;
}

bool read_format(std::span<const uint8_t> chunk, Stream& out, std::string* error) {
    if (chunk.size() < 16) return refuse(error, "the fmt chunk has only " + std::to_string(chunk.size()) + " bytes");
    const uint32_t format = read16(chunk, 0);
    out.channels = read16(chunk, 2);
    out.rate = read32(chunk, 4);
    out.frame_bytes = read16(chunk, 12);
    out.joint_stereo = false;
    if (format == kTagAtrac3) {
        // Behind the 18 bytes that every codec's `fmt ` has: a version, samples of a frame, whether the stereo is joint (twice), a factor and a zero.
        if (chunk.size() < 26) return refuse(error, "the fmt chunk of ATRAC3 has only " + std::to_string(chunk.size()) + " bytes");
        out.codec = Codec::Atrac3;
        out.joint_stereo = read16(chunk, 24) != 0;
        if (out.channels != 1 && out.channels != 2) return refuse(error, "ATRAC3 with " + std::to_string(out.channels) + " channels");
    } else if (format == kTagExtensible) {
        if (chunk.size() < 40 || !std::equal(kAtrac3plus.begin(), kAtrac3plus.end(), chunk.begin() + 24)) return refuse(error, "an extensible fmt chunk that is not of ATRAC3plus");
        out.codec = Codec::Atrac3plus;
        if (out.channels == 0 || out.channels == 5 || out.channels > 8) return refuse(error, "ATRAC3plus with " + std::to_string(out.channels) + " channels");
    } else {
        return refuse(error, "the frames are not ATRAC3 or ATRAC3plus but of format " + std::to_string(format));
    }
    if (out.rate == 0) return refuse(error, "a sample rate of 0");
    if (out.frame_bytes == 0) return refuse(error, "frames of 0 bytes");
    return true;
}

struct Front {                                          // what `fact` says about the start: samples before the sound, without and with what the decoder adds
    uint32_t encoder = 0, loops = 0;
};

void read_fact(std::span<const uint8_t> chunk, File& out, Front& front) {
    if (chunk.size() >= 4) out.samples = read32(chunk, 0);
    if (chunk.size() >= 8) front.encoder = front.loops = read32(chunk, 4);
    if (chunk.size() >= 12) front.loops = read32(chunk, 8);
}

bool read_loops(std::span<const uint8_t> chunk, File& out, std::string* error) {
    if (chunk.size() < 36) return true;
    const uint32_t count = read32(chunk, 28);
    if (count > (chunk.size() - 36) / 24) return refuse(error, "the smpl chunk has no room for its " + std::to_string(count) + " loops");
    out.loops.clear();
    for (uint32_t i = 0; i < count; ++i) {
        const size_t at = 36 + size_t{i} * 24;          // number, kind, first sample, last sample, fraction, how often
        const File::Loop loop{read32(chunk, at + 8), read32(chunk, at + 12), read32(chunk, at + 20)};
        if (loop.begin > loop.end) return refuse(error, "loop " + std::to_string(i) + " ends before it begins");
        out.loops.push_back(loop);
    }
    return true;
}
}  // namespace

bool parse_at3(std::span<const uint8_t> file, File& out, std::string* error) {
    out = {};
    if (file.size() < 12 || read32(file, 0) != tag("RIFF") || read32(file, 8) != tag("WAVE")) return refuse(error, "not a RIFF file");

    bool has_format = false, has_data = false;
    Front front;
    size_t at = 12;
    while (file.size() - at >= 8) {
        const uint32_t name = read32(file, at), bytes = read32(file, at + 4);
        at += 8;
        const size_t there = std::min<size_t>(bytes, file.size() - at);
        const std::span<const uint8_t> chunk = file.subspan(at, there);
        if (name == tag("data")) {
            if (!has_data) {
                out.data = at;
                out.data_bytes = bytes;
            }
            has_data = true;
        } else if (there < bytes) {
            break;                                      // the file goes on, but not here
        } else if (name == tag("fmt ")) {
            if (has_format) return refuse(error, "two fmt chunks");
            if (!read_format(chunk, out.stream, error)) return false;
            has_format = true;
        } else if (name == tag("fact")) {
            read_fact(chunk, out, front);
        } else if (name == tag("smpl")) {
            if (!read_loops(chunk, out, error)) return false;
        }
        at += there;
        if (bytes % 2 != 0 && at < file.size()) ++at;   // chunks begin at even places
    }
    if (!has_format) return refuse(error, "no whole fmt chunk in the first " + std::to_string(file.size()) + " bytes");
    if (!has_data) return refuse(error, "no data chunk in the first " + std::to_string(file.size()) + " bytes");

    out.delay = front.encoder + (out.stream.codec == Codec::Atrac3plus ? kLateAtrac3plus : kLateAtrac3);
    // The file counts loops from its first sample, the encoder's front included; here they count from the sound itself.
    for (File::Loop& loop : out.loops) {
        loop.begin -= std::min(loop.begin, front.loops);
        loop.end -= std::min(loop.end, front.loops);
    }
    return true;
}

}  // namespace nue::legacy::atrac
