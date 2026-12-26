// The effects of the audio renderer. renderer/ keeps one behind each effect slot and runs it in the order of its mix; effects/ knows nothing of updates and voices.
#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace nue::legacy::nx {

enum class EffectKind : uint8_t { Invalid, BufferMix, Aux, Delay, Reverb, Reverb3d, BiquadFilter, Limiter, Capture, Compressor };             // the console's numbers

class Effect {
public:
    virtual ~Effect() = default;
    // The part of the title's effect parameter that belongs to the kind: 0x80 bytes from offset 0x20 on (0x18 before revision 9). `revision`: the number after "REV0".
    virtual void set(std::span<const uint8_t> parameters, uint32_t revision) = 0;
    // The mix's buffers, `samples` in each, with the 15 bits of fraction gone: a full-scale sample is 32767. The effect takes its inputs and outputs by the indices in its
    // parameters. When it is off, what it holds is cleared and nothing else happens.
    virtual void process(std::span<int32_t* const> buffers, uint32_t samples, bool enabled) = 0;
    virtual void results(std::span<uint8_t> out) { (void)out; }                             // what the title reads back (limiter), from revision 9 on
    virtual uint64_t work_bytes() const { return 0; }
};
std::unique_ptr<Effect> create_effect(EffectKind kind, uint32_t sample_rate);

}  // namespace nue::legacy::nx
