// The sound of GameCube and Wii: the audio interface (a stream of finished samples), the DSP with its mailboxes, and models of the programs that games send to it.
// The DSP itself is not emulated: its ROM is firmware. A program is recognised by its bytes; an unknown one answers the protocol and is silent, and the log says so.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"

#include <functional>
#include <memory>
#include <span>

namespace nue::legacy::dol {

// Finished sound: stereo, left first, at 32,000 or 48,000 Hz. These are the consoles' names for the rates; the GameCube's clock really makes 32,028 and 48,043. The calls
// come when the console has played the frames, on the thread of the guest: this pace is what paces the game.
class SoundSink {
public:
    virtual ~SoundSink() = default;
    virtual void push(std::span<const int16_t> stereo, uint32_t rate) = 0;
    virtual void stream(std::span<const int16_t> stereo, uint32_t rate, float left, float right) { push(stereo, rate); (void)left; (void)right; }    // the disc's own stream
};
std::unique_ptr<SoundSink> make_nue_sink(Clock& clock);             // over host_sound::Push, which keeps about 40 ms between the console's clock and the device's

class AudioRam {                                                    // 16 MiB beside the processor's memory. The Wii has none
public:
    virtual ~AudioRam() = default;
    virtual std::span<uint8_t> bytes() = 0;
};

// What a model of a DSP program works with. It may call these from start() on, also later, from an event of the clock (which it takes back in its destructor). The mailbox
// holds one mail: further ones wait in the order they were sent until the processor has read those before them.
struct DspPort {
    Machine& machine;
    std::span<uint8_t> audio_ram;                                   // empty on the Wii
    std::function<void(uint32_t)> mail;                             // to the processor, which always sees bit 31 set: the mailbox is full
    std::function<void()> interrupt;                                // DSP interrupt (bit 7 of the control register), when the mail sent last can be read
};
class DspProgram {
public:
    virtual ~DspProgram() = default;
    virtual void start() = 0;                                       // the processor sent it and jumped to it
    virtual void mail(uint32_t value) = 0;                          // from the processor, as it was written
    // The SDK lets several programs take turns. One that has sent 0xDCD10002 (it yields) or 0xDCD10003 (it is done) is told what to do by a mail 0xCDD1xxxx. The device
    // carries out 0xCDD10001 (another program) and 0xCDD10002 (back to the ROM) by itself; 0xCDD10000 and 0xCDD10003 (go on) arrive here as mails.
    virtual void resume() {}                                        // its turn again: 0xDCD10001 and the interrupt were sent for it
    virtual void signal() {}                                        // the processor set bit 1 of the control register
};
// A maker looks at the program the game sent, and returns null when it is not one of its kind.
using MakeProgram = std::unique_ptr<DspProgram> (*)(std::span<const uint8_t> code, DspPort port);
// The number under which the lists of the emulators have a program: every byte is added without carry, then the whole turned left by three bits.
uint32_t program_hash(std::span<const uint8_t> code);

// 0x0C005000: mailboxes, control, ARAM transfers, the DMA of finished sound.
class DspInterface : public Device {
public:
    static std::unique_ptr<DspInterface> create(Machine machine, SoundSink& sink, bool audio_ram);
    static constexpr uint32_t kBase = 0x0C005000, kBytes = 0x200;
    virtual void add_programs(std::span<const MakeProgram> makers) = 0;     // asked in the order they were added
    virtual void set_rate(uint32_t rate) = 0;                       // of the DMA: the audio interface knows it
    virtual AudioRam* audio_ram() { return nullptr; }               // null on the Wii
};
// 0x0C006C00 (0x0D006C00): rates, volume and the sample counter of the disc's stream.
class AudioInterface : public Device {
public:
    static std::unique_ptr<AudioInterface> create(Machine machine, DspInterface& dsp, SoundSink& sink);
    static constexpr uint32_t kBytes = 0x20;
    // The next bytes of the stream the disc drive plays, decoded as the drive does it: int16_t of the host, left first. `block` is filled whole; false: nothing plays now
    // (the question comes again with the next block, as long as the game has the stream's clock running).
    using Fetch = std::function<bool(std::span<uint8_t> block)>;
    virtual void set_stream(Fetch fetch) = 0;
};

// Models: the SDK's AX library in the form of either console, Nintendo's JAudio, the boot stub, the card's unlock, the Game Boy Advance handshake.
std::span<const MakeProgram> common_programs();
std::span<const MakeProgram> gamecube_ax_programs();
std::span<const MakeProgram> wii_ax_programs();
std::span<const MakeProgram> jaudio_programs();

}  // namespace nue::legacy::dol
