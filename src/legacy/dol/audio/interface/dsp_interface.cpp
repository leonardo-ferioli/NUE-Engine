// The registers at 0x0C005000, and the interrupt that three devices share: audio DMA, ARAM, DSP.
#include "common/note.hpp"
#include "interface/aram.hpp"
#include "interface/audio_dma.hpp"
#include "interface/core.hpp"
#include "nue_legacy/dol/audio/audio.hpp"

#include <cstdint>
#include <memory>

namespace nue::legacy::dol {
namespace audio {
namespace {
constexpr uint32_t kMailToHigh = 0x00, kMailToLow = 0x02, kMailFromHigh = 0x04, kMailFromLow = 0x06, kControl = 0x0A;
// The bits of the control register. The mask of each interrupt is the bit above it.
constexpr uint16_t kReset = 1 << 0, kSignal = 1 << 1, kHalt = 1 << 2, kDmaDone = 1 << 3, kAramDone = 1 << 5, kMail = 1 << 7;
constexpr uint16_t kAramBusy = 1 << 9, kStubBusy = 1 << 10, kFromRom = 1 << 11;
constexpr uint16_t kCauses = kDmaDone | kAramDone | kMail, kMasks = kCauses << 1;
constexpr uint64_t kStubTicks = 130;                                // how long the load of the stub shows, as measured on a Wii

class DspDevice final : public DspInterface {
public:
    DspDevice(Machine machine, SoundSink& sink, bool audio_ram)
        : machine_(machine), ram_(audio_ram ? std::make_unique<AudioMemory>() : nullptr), aram_(machine_, bytes(), [this] { raise(kAramDone); }),
          dma_(machine_, sink, !audio_ram, [this] { raise(kDmaDone); }), core_(machine_, bytes(), [this] { raise(kMail); }) {}

    void add_programs(std::span<const MakeProgram> makers) override { core_.add_programs(makers); }
    void set_rate(uint32_t rate) override { dma_.set_rate(rate); }
    AudioRam* audio_ram() override { return ram_.get(); }

    uint32_t read(uint32_t offset, uint32_t size) override {
        if (size == 4) {
            const uint32_t high = read_half(offset);                // in this order: the lower half of a mail empties the mailbox
            return high << 16 | read_half(offset + 2);
        }
        if (size == 2) return read_half(offset);
        const uint32_t half = read_half(offset & ~1u);
        return offset & 1 ? half & 0xFF : half >> 8;
    }
    void write(uint32_t offset, uint32_t value, uint32_t size) override {
        if (size == 4) {
            write_half(offset, uint16_t(value >> 16));
            write_half(offset + 2, uint16_t(value));
        } else if (size == 2) {
            write_half(offset, uint16_t(value));
        } else if (seen_.first(0x10000 | offset)) {
            DOL_AUDIO_LOG(NUE_LOG_WARN, "a single byte is written to a register of the DSP (0C005%03X): left out", unsigned(offset));
        }
    }

private:
    std::span<uint8_t> bytes() { return ram_ ? ram_->bytes() : std::span<uint8_t>(); }

    uint16_t read_half(uint32_t offset) {
        switch (offset) {
            case kMailToHigh: return core_.inbox_high();
            case kMailToLow: return core_.inbox_low();
            case kMailFromHigh: return core_.to_processor().high();
            case kMailFromLow: return core_.to_processor().take_low();
            case kControl: return control();
            default: break;
        }
        if (AramDma::mine(offset)) return aram_.read(offset);
        if (AudioDma::mine(offset)) return dma_.read(offset);
        if (seen_.first(offset)) DOL_AUDIO_LOG(NUE_LOG_WARN, "a register of the DSP that has no name is read (0C005%03X): 0", unsigned(offset));
        return 0;
    }
    void write_half(uint32_t offset, uint16_t value) {
        switch (offset) {
            case kMailToHigh: core_.write_high(value); return;
            case kMailToLow: core_.write_low(value); return;
            case kMailFromHigh:
            case kMailFromLow: break;                               // the DSP's mailbox is not for writing
            case kControl: set_control(value); return;
            default:
                if (AramDma::mine(offset)) { aram_.write(offset, value); return; }
                if (AudioDma::mine(offset)) { dma_.write(offset, value); return; }
        }
        if (seen_.first(0x20000 | offset)) DOL_AUDIO_LOG(NUE_LOG_WARN, "a register of the DSP that is not for writing is written (0C005%03X, %04X)", unsigned(offset), unsigned(value));
    }

    uint16_t control() const {
        uint16_t v = causes_ | masks_;
        if (core_.signal_waits()) v |= kSignal;
        if (core_.halted()) v |= kHalt;
        if (aram_.busy()) v |= kAramBusy;
        if (machine_.clock.now() < stub_until_) v |= kStubBusy;
        if (from_rom_) v |= kFromRom;
        return v;                                                   // a reset is over when anyone looks
    }
    void set_control(uint16_t value) {
        causes_ &= uint16_t(~(value & kCauses));                    // writing a 1 acknowledges
        masks_ = value & kMasks;
        const bool was_from_rom = from_rom_;
        from_rom_ = value & kFromRom;
        if (value & kReset) {
            dma_.reset();
            core_.reset(from_rom_);
        }
        if (was_from_rom && !from_rom_) {
            stub_until_ = machine_.clock.now() + kStubTicks;
            core_.load_stub();
        }
        core_.halt(value & kHalt);
        if (value & kSignal) core_.signal();
        tell();
    }

    void raise(uint16_t cause) { causes_ |= cause; tell(); }
    void tell() { machine_.interrupts.set(Interrupt::Dsp, (causes_ & masks_ >> 1) != 0); }

    Machine machine_;
    const std::unique_ptr<AudioMemory> ram_;
    AramDma aram_;
    AudioDma dma_;
    Core core_;
    uint16_t causes_ = 0, masks_ = 0;
    bool from_rom_ = true;
    uint64_t stub_until_ = 0;
    Seen seen_;
};
}  // namespace
}  // namespace audio

std::unique_ptr<DspInterface> DspInterface::create(Machine machine, SoundSink& sink, bool audio_ram) {
    return std::make_unique<audio::DspDevice>(machine, sink, audio_ram);
}

}  // namespace nue::legacy::dol
