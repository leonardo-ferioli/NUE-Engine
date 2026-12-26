// The Game Boy Advance put together: registers, interrupts, timers, DMA, BIOS calls and the save memory around the pieces of parts.hpp.
//
//   auto cartridge = gba::read_cartridge(file, false, &error);
//   auto picture = gba::create_picture_unit(); auto sound = gba::create_sound_unit();
//   gba::ConsoleConfig config; config.cartridge = &*cartridge; config.picture = picture.get(); config.sound = sound.get(); config.keys = &keys;
//   auto console = gba::Console::create(config);
//   console->machine().code().attach(game_module);
//   while (running) { console->run_frame(); show(picture->picture()); }
#pragma once
#include "nue_legacy/gba/bridge/machine.hpp"
#include "nue_legacy/gba/loader/cartridge.hpp"

namespace nue::legacy::gba {

struct ConsoleConfig {
    const Cartridge* cartridge = nullptr;       // stays while the console exists
    PictureUnit* picture = nullptr;
    SoundUnit* sound = nullptr;
    Keys* keys = nullptr;
    SerialPort* serial = nullptr;
    CartridgeDevice* device = nullptr;
    SaveKind save = SaveKind::None;             // None: what the cartridge says
    std::vector<uint8_t> save_data;             // as other players write it (.sav); empty: new
};

class Console {
public:
    static std::unique_ptr<Console> create(const ConsoleConfig& config);
    virtual ~Console() = default;
    virtual Machine& machine() = 0;
    virtual void reset() = 0;                   // and start again
    virtual void run_frame() = 0;               // to the next vertical blank
    virtual uint64_t frames() const = 0;
    // The save memory, and whether it changed since the last call. A program writes it to a file when it has been the same for some frames.
    virtual std::span<const uint8_t> save_data() const = 0;
    virtual bool save_changed() = 0;
};

}  // namespace nue::legacy::gba
