// WMA 1 / WMA 2 frame decoder (format tags 0x0160 and 0x0161). Knows nothing about files: dec_wma.cpp feeds it from ASF.
#pragma once
#include <cstdint>
#include <memory>

namespace nuea {

struct WmaFormat {
    uint32_t version = 2;                       // 1 or 2
    uint32_t sample_rate = 0, channels = 0;     // up to 48000 Hz, 1 or 2 channels
    uint32_t bytes_per_second = 0;              // the bitstream layout depends on it
    uint32_t block_bytes = 0;                   // nBlockAlign
    uint32_t flags = 0;                         // from the codec's extra data: bit 0 = Huffman coded exponents, 1 = bit reservoir, 2 = variable block length
    // Reads the codec's own fields of a WAVEFORMATEX (`size` bytes from wFormatTag on). false: not WMA 1 / 2, or out of the supported range.
    bool parse(const uint8_t* wfx, uint32_t size);
};

class WmaDecoder {
public:
    static constexpr uint32_t kMaxFrame = 2048, kMaxChannels = 2;
    virtual ~WmaDecoder() {}
    static std::unique_ptr<WmaDecoder> create(const WmaFormat& f);      // all memory is taken here

    virtual uint32_t frame_samples() const = 0;                         // 512, 1024 or 2048
    // Frames that a block completes. `first`: it is the first block of the stream, where the frame that began "before" it does not exist.
    virtual uint32_t frames_in(const uint8_t* block, bool first) const = 0;
    // false: a frame needs state from every block before it, so decoding can only begin at the first block.
    virtual bool can_start_anywhere() const = 0;

    // `frame`: number in the stream of the next frame; it puts the generator of the coded noise where it would be.
    virtual void reset(uint64_t frame) = 0;
    // Begins a block of block_bytes; the bytes must stay valid while its frames are decoded. Returns frames_in(). Without the block before it the first of those
    // frames comes out as silence.
    virtual uint32_t begin(const uint8_t* block, bool first) = 0;
    // The next frame of the block: frame_samples() planar samples per channel. false: damaged (or not complete), it is silence with the previous frame faded out.
    // The samples are one frame late: half a frame of codec delay, and half that waits for the overlap.
    virtual bool frame(float* out) = 0;
    virtual void silence(float* out) = 0;                               // a frame that is not there
    virtual void tail(float* out) = 0;                                  // after the last frame: what is left of it, faded out
};

}  // namespace nuea
