// The two signal processors of the audio chip, of Motorola's DSP56300 family: 24-bit words, three memories. The global processor (GP) runs the effects the game loads
// on the 32 mix bins; the encode processor (EP) makes the final stereo or 5.1, and AC-3 if asked. The game writes program and data through windows of the chip's
// registers and lets them run once per frame.
#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace nue::legacy::xbox::audio {

// What the chip gives a processor besides its memories.
class DspPorts {
public:
    virtual ~DspPorts() = default;
    // The DMA engine moves words between the DSP's memory and the console's: buffer 0 to 3 are output rings, 4 and 5 input rings, 0xE and 0xF scratch memory. `offset` and
    // sizes in bytes. The words are 24 bits in the low part.
    virtual void read(unsigned buffer, uint32_t offset, std::span<uint32_t> words, unsigned bytes_per_word) = 0;
    virtual void write(unsigned buffer, uint32_t offset, std::span<const uint32_t> words, unsigned bytes_per_word) = 0;
    virtual void interrupt() = 0;                                               // the program asks for the chip's interrupt
};

struct DspDesc { bool encoder = false; DspPorts* ports = nullptr; };           // the sizes: GP X 4096 and mix 1024, Y 2048, P 4096 words; EP X 3072, Y 256, P 4096

class Dsp {
public:
    enum class Space : uint8_t { X, Y, P, Mix };                                // Mix: the 32 bins of 32 samples, which the GP sees at X:0x1400
    static std::unique_ptr<Dsp> create(const DspDesc& desc);                    // null while package xbox-audio-dsp has not written it: the chip goes round it
    virtual ~Dsp() = default;
    virtual uint32_t read(Space space, uint32_t address) const = 0;             // out of range: 0
    virtual void write(Space space, uint32_t address, uint32_t word) = 0;
    virtual void reset(bool running) = 0;                                       // true: starts at P:0
    virtual bool running() const = 0;
    // One frame of the chip: raises the program's start-of-frame, and runs until it waits for the next one or `instructions` are spent. False: it stopped at something it
    // does not know, which `error` names; the chip then goes round this processor.
    virtual bool frame(uint32_t instructions) = 0;
    virtual const char* error() const = 0;
};

}  // namespace nue::legacy::xbox::audio
