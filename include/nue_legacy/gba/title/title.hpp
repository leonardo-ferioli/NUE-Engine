// A Game Boy Advance title with everything it needs: what a port calls.
//
//   gba::TitleConfig config;
//   config.rom = read_file("game.gba"); config.save_path = "user:game.sav"; config.gpu = &gpu;
//   auto title = gba::Title::create(config, game_module, &error);
//   while (running) { poll_events(); title->run_frame(); }
#pragma once
#include "nue_legacy/gba/audio/sound.hpp"
#include "nue_legacy/gba/gfx/picture.hpp"
#include "nue_legacy/gba/input/keys.hpp"
#include "nue_legacy/gba/net/serial.hpp"
#include "nue_legacy/gba/system/console.hpp"
#include "nue_legacy/lcd/screen.hpp"

namespace nue::legacy::gba {

struct TitleConfig {
    std::vector<uint8_t> rom;
    bool multiboot = false;
    std::string save_path;                      // of NUE's virtual file system; empty: nothing is kept
    d3d11x::Gpu* gpu = nullptr;                 // null: no picture is shown (tests read picture())
    bool sound = true;                          // through nue_legacy/host_sound
    lcd::Layout layout;
    Keys* keys = nullptr;                       // null: NUE's input
    CartridgeDevice* device = nullptr;          // null: a clock when the cartridge names its library
    Peer* peer = nullptr;                       // null: nothing at the other end of the cable
    SaveKind save = SaveKind::None;             // None: what the cartridge says
};
class Title {
public:
    static std::unique_ptr<Title> create(const TitleConfig& config, const arm::A32Module& module, std::string* error);
    virtual ~Title() = default;                 // writes the save
    virtual void run_frame() = 0;               // one frame of guest time, its picture shown, its sound handed on
    virtual Console& console() = 0;
    virtual std::span<const uint16_t> picture() const = 0;
};

}  // namespace nue::legacy::gba
