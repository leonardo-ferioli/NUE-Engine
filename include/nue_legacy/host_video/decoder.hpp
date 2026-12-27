// Video streams of the consoles' decoder libraries (cellVdec of PlayStation 3, h264 of Wii U). NUE has no H.264 or MPEG-2 decoder: this is the place where a port
// plugs in one, the system's or its own. Without it `black_decoder` answers: pictures of the right size at the right times, black, so that a game goes on after its film.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::host_video {

enum class Codec : uint32_t { H264, Mpeg2, DivX };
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
struct StreamInfo { uint32_t width = 0, height = 0, crop_left = 0, crop_top = 0, crop_width = 0, crop_height = 0, profile = 0, level = 0, reference_frames = 0; uint32_t rate_numerator = 0, rate_denominator = 0; bool interlaced = false; };
bool read_h264(std::span<const uint8_t> annex_b, StreamInfo& out);               // from the first sequence parameter set
bool read_mpeg2(std::span<const uint8_t> stream, StreamInfo& out);               // from the first sequence header and its extension
enum class UnitType : uint32_t { Unknown, I, P, B };
UnitType unit_type(Codec codec, std::span<const uint8_t> unit);

}  // namespace nue::legacy::host_video
