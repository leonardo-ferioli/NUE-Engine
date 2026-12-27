// The display. The chip that makes the picture is the title's to program, but for the timing and the television encoder, which the kernel writes. Here the host program is told what
// the picture is (SystemConfig::on_display_mode), and the chip gets the picture's address.
#include "av/modes.hpp"
#include "ex/settings.hpp"
#include "hal/smbus.hpp"
#include "kernel.hpp"

namespace nue::legacy::xbox::system {
namespace {
using namespace av;

constexpr uint32_t kPictureAddress = 0x600800;              // in the chip's registers

struct Display {
    uint32_t word = 0, pitch = 0, format = 0;               // of the last AvSetDisplayMode
    Mode mode;
    bool blank = false;
    uint32_t refresh = 0;                                   // what the host program was told
    uint32_t saved = 0;                                     // AvSetSavedDataAddress
};

void show(Kernel& k, Display& d) {
    if (d.mode.refresh && d.mode.refresh != d.refresh) {
        d.refresh = d.mode.refresh;
        if (k.config.on_refresh_rate) k.config.on_refresh_rate(d.refresh);
    }
    if (!k.config.on_display_mode) return;
    if (d.blank || !d.mode.width) k.config.on_display_mode(0, 0, 0, 0);
    else k.config.on_display_mode(d.mode.width, d.mode.height, d.pitch, d.format);
}

// ---- the encoder's two filters, for its chip as smbus.hpp has it
void set_flicker_filter(Kernel& k, uint32_t level) {        // 0 none, 1 to 5
    std::array<uint8_t, 256>& encoder = k.state<hal::Smbus>().encoder;
    if (level == 0) { encoder[0xC8] |= 0x40; return; }
    const uint8_t code = level < 4 ? uint8_t(level) : uint8_t(0);                   // 0 is the strongest one
    encoder[0xC8] = uint8_t((encoder[0xC8] & 0x80) | code | code << 3);             // brightness and colour alike
    encoder[0x34] = level == 5 ? 0x80 : 0;                                          // 5 also looks where there is something to filter
}
void set_soft_filter(Kernel& k, bool on) {
    uint8_t& r = k.state<hal::Smbus>().encoder[0x96];
    r = uint8_t((r & 0x0F) | (on ? 0x10 : 0));
}

// The console sets everything in steps and is called until it says 0. There is nothing to wait for here.
uint32_t AvSetDisplayMode(X86Context& ctx, uint32_t registers, uint32_t, uint32_t word, uint32_t format, uint32_t pitch, uint32_t picture) {
    Kernel& k = Kernel::of(ctx);
    Display& d = k.state<Display>();
    if (!describe(word, d.mode)) k.bridge.log("xbox: AvSetDisplayMode: no size is known for mode " + Kernel::hex(word) + ": the display stays dark");
    d.word = word;
    d.pitch = pitch;
    d.format = format;
    d.blank = false;                                        // the encoder's registers are all new
    set_flicker_filter(k, 5);
    set_soft_filter(k, false);
    show(k, d);
    k.bridge.write(ctx, (registers ? registers : kGfxBase) + kPictureAddress, 4, picture);
    return 0;
}

enum Option : uint32_t {
    kCopyProtection = 1, kCaptionsOn = 2, kCaptionsOff = 3, kCaptions = 4, kCaptionsStatus = 5, kCapabilities = 6, kBlank = 9, kCopyProtectionNow = 10, kFlickerFilter = 11, kForgetMode = 12,
    kCurrentMode = 13, kSoftFilter = 14, kField = 15, kEncoderType = 16, kTableVersion = 17, kCopyGeneration = 18, kWideSignal = 19,
};
void AvSendTVEncoderOption(X86Context& ctx, uint32_t, uint32_t option, uint32_t value, Guest<uint32_t> result) {
    Kernel& k = Kernel::of(ctx);
    Display& d = k.state<Display>();
    const auto answer = [&](uint32_t v) { if (result) *k.ptr(result) = v; };
    switch (option) {
    // The cable, the region's standard and rate, and what the owner says his television can do. Direct3D looks for a mode by these bits.
    case kCapabilities: {
        const ex::Settings& s = ex::Settings::of(k);
        answer((k.config.av_pack & 0xFF) | (s.number(ex::kAvRegion) & 0x00C00F00) | (s.number(ex::kVideo) & 0xFFFFF000));
        break;
    }
    case kBlank:
        if (d.blank == (value != 0)) break;
        d.blank = value != 0;
        if (d.word) show(k, d);
        break;
    case kFlickerFilter: set_flicker_filter(k, value); break;
    case kSoftFilter: set_soft_filter(k, value != 0); break;
    case kForgetMode: d.word = 0; break;                    // the next mode is set from the ground up: it always is
    case kCurrentMode: answer(d.word); break;
    case kField: answer(uint32_t(k.bridge.clock().now() / 1000 * (d.mode.refresh ? d.mode.refresh : 60) / 1'000'000) & 1); break;       // which half of an interlaced picture
    case kCaptionsStatus: case kTableVersion: answer(0); break;
    case kEncoderType: answer(0); break;                    // the chip that answers in smbus.hpp
    // Signals beside the picture, for video recorders and televisions. Nothing here listens to them.
    case kCopyProtection: case kCopyProtectionNow: case kCopyGeneration: case kCaptionsOn: case kCaptionsOff: case kCaptions: case kWideSignal: break;
    default: k.log_once("xbox: AvSendTVEncoderOption: option " + std::to_string(option) + " is not known");
    }
}

// The address of a picture that is to stay on the display while the console starts another executable.
uint32_t AvGetSavedDataAddress(X86Context& ctx) { return Kernel::of(ctx).state<Display>().saved; }
void AvSetSavedDataAddress(X86Context& ctx, uint32_t address) { Kernel::of(ctx).state<Display>().saved = address; }
}  // namespace

void add_av(Kernel& k) {
    Exports& e = k.bridge.exports();
    NUE_XBOX_EXPORT(e, AvGetSavedDataAddress);
    NUE_XBOX_EXPORT(e, AvSendTVEncoderOption);
    NUE_XBOX_EXPORT(e, AvSetDisplayMode);
    NUE_XBOX_EXPORT(e, AvSetSavedDataAddress);
}

}  // namespace nue::legacy::xbox::system
