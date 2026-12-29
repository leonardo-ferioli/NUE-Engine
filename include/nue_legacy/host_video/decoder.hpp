// Video streams of the consoles' decoder libraries (cellVdec of PlayStation 3, h264 of Wii U). NUE has no H.264 or MPEG-2 decoder: this is the place where a port
// plugs in one, the system's or its own. Without it `black_decoder` answers: pictures of the right size at the right times, black, so that a game goes on after its film.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::host_video {

enum class Codec : uint32_t { H264, Mpeg2, DivX };        // Mpeg2 takes MPEG-1 as well; DivX is MPEG-4 part 2
inline constexpr int64_t no_time = INT64_MIN;             // the time of a unit whose container gave none (many films give one for some pictures only)
struct Picture {                                        // 4:2:0, 8 bits
    uint32_t width = 0, height = 0;                     // of the coded picture; what is shown is the crop
    uint32_t crop_left = 0, crop_top = 0, crop_width = 0, crop_height = 0;
    std::span<const uint8_t> y, u, v;
    uint32_t y_pitch = 0, uv_pitch = 0;
    int64_t time = 0;                                   // as given with the unit it came from
    uint64_t user = 0;
    uint32_t type = 0;                                  // 0 I, 1 P, 2 B
};
class Decoder {
public:
    virtual ~Decoder() = default;
    // One access unit. Pictures come out in the order they are shown, some units later: `out` is called for each, and its planes live until it returns. false: damaged.
    virtual bool decode(std::span<const uint8_t> unit, int64_t time, uint64_t user, const std::function<void(const Picture&)>& out) = 0;
    virtual void flush(const std::function<void(const Picture&)>& out) = 0;      // the pictures still inside
    virtual void reset() = 0;
};
using MakeDecoder = std::function<std::unique_ptr<Decoder>(Codec codec)>;       // null for a codec it does not know
void set_decoder(MakeDecoder make);
std::unique_ptr<Decoder> make_decoder(Codec codec);     // the port's, or the black one. Never null
std::unique_ptr<Decoder> black_decoder(Codec codec);

// What the headers of a stream say, for the memory and the timing a library has to answer before the first picture.
struct StreamInfo {
    uint32_t width = 0, height = 0, crop_left = 0, crop_top = 0, crop_width = 0, crop_height = 0;        // the coded picture, whole macroblocks, and what is shown of it
    uint32_t profile = 0, level = 0;                    // as the stream writes them: 100 and 41 for High at 4.1; MPEG-2: 4 and 8 for Main at Main; DivX: the object type, and no level
    uint32_t reference_frames = 0;
    uint32_t rate_numerator = 0, rate_denominator = 0;  // frames in a second, in lowest terms; 0 / 0: the stream does not say
    bool interlaced = false;                            // may have fields
    bool fixed_rate = false;                            // the stream promises to keep to that rate
    uint32_t reorder_frames = 0;                        // how many pictures may have to wait for one that is decoded after them and shown before
    uint32_t sample_width = 0, sample_height = 0;       // the shape of a sample, 1 : 1 for square ones; 0 : 0: the stream does not say
    uint32_t colour_primaries = 2, transfer = 2, matrix = 2;     // the numbers of H.264 tables E-3 to E-5, the same in MPEG-2. matrix: 1 BT.709, 5 and 6 BT.601; 2: not said
    bool full_range = false;                            // luma from 0 to 255, not from 16 to 235
};
// Each leaves `out` alone and gives false when there is no header, or a damaged or a cut one.
bool read_h264(std::span<const uint8_t> annex_b, StreamInfo& out);               // from the first sequence parameter set
bool read_mpeg2(std::span<const uint8_t> stream, StreamInfo& out);               // from the first sequence header and its extension; without one it is MPEG-1
bool read_mpeg4(std::span<const uint8_t> stream, StreamInfo& out);               // from the first video object layer (DivX)
enum class UnitType : uint32_t { Unknown, I, P, B };
UnitType unit_type(Codec codec, std::span<const uint8_t> unit);                  // of the first slice or picture header

}  // namespace nue::legacy::host_video
