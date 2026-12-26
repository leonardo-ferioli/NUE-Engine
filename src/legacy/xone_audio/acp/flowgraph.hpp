// A flowgraph: a list of 64-bit commands in the audio memory, run for 128 samples at a time. Known commands (the low 5 bits):
//    1  a mixing buffer:        number at bit 33 (13 bits); bits 13 and 23: how many write to it and how many read it
//    2  SRC context to buffers: context at 13 (12 bits), left at 25, right at 38 (13 bits each)
//   16  buffer to DMA context:  buffer at 14 (13 bits), context at 27 (12 bits)
#pragma once
#include "acp/messages.hpp"
#include "acp/resampler.hpp"
#include "acp/xma_voices.hpp"

namespace nue::legacy::xone::audio::acp {

class Shape {                                               // the part of the processor that runs them. One thread
public:
    explicit Shape(Messages& messages) : messages_(messages), index_(8192, 0) {}
    void start_xma(uint32_t i);
    void fill_xma(uint32_t i, uint32_t which) { voices_.input(i, which); }
    void advance_dma(uint32_t i, uint32_t blocks);          // the title took that many blocks
    void run(uint32_t address, uint32_t commands);
private:
    struct Buffer { alignas(64) float s[kSamples]; };
    Buffer* buffer(uint32_t number, bool make);
    void resample(uint32_t context, uint32_t left, uint32_t right);
    void write_dma(uint32_t context, uint32_t from);
    Messages& messages_;
    XmaVoices voices_;
    std::vector<std::unique_ptr<Resampler>> sources_;       // one per SRC context that was used
    std::vector<uint16_t> index_;                           // number of a mixing buffer -> 1 + place in buffers_
    std::vector<uint16_t> named_;
    std::vector<std::unique_ptr<Buffer>> buffers_;
    uint32_t used_ = 0, odd_ = 0;                           // buffers of this run; commands already warned about
};

}  // namespace nue::legacy::xone::audio::acp
