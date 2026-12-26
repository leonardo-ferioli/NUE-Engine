// What a host program can put in the place of the layer's own movie decoding: a phone has a decoder of its own that costs no battery. Without it the layer decodes with what it has
// (src/legacy/ps4/system/media/README.md says which codecs), and a movie it cannot decode ends as soon as it begins, which titles take as a movie that was skipped.
//
//   nue::legacy::ps4::set_video_decoder([](nue::legacy::ps4::VideoCodec codec) { return std::make_unique<MyDecoder>(codec); });         before the title starts
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::ps4 {

enum class VideoCodec : uint8_t { H264, Hevc, Vp9 };

// One picture in the layout titles read: NV12, a plane of luma and one of interleaved chroma at half the size.
struct VideoPicture {
    uint32_t width = 0, height = 0;                    // what is to be seen
    uint32_t pitch = 0, rows = 0;                      // of the luma plane in memory; the chroma plane follows with the same pitch and half the rows
    int64_t time_us = 0;                               // of the unit it was made from
    std::vector<uint8_t> pixels;
};

class VideoDecoder {
public:
    virtual ~VideoDecoder() = default;
    // One access unit of the stream, with start codes (Annex B). False: damaged or not supported; the next one may be good.
    virtual bool decode(std::span<const uint8_t> unit, int64_t time_us) = 0;
    virtual bool take(VideoPicture& out) = 0;          // the next picture in the order of showing; false: none is ready
    virtual void finish() = 0;                         // no more units come: what is held back is ready now
    virtual void reset() = 0;                          // after a jump: forgets everything, the next unit begins a sequence
};
using MakeVideoDecoder = std::function<std::unique_ptr<VideoDecoder>(VideoCodec codec)>;       // null: not this codec
void set_video_decoder(MakeVideoDecoder make);         // null: the layer's own again

}  // namespace nue::legacy::ps4
