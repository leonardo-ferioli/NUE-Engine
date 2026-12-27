// A Nintendo DS title with everything it needs: what a port calls. As gba/title/title.hpp.
#pragma once
#include "nue_legacy/lcd/screen.hpp"
#include "nue_legacy/nds/audio/sound.hpp"
#include "nue_legacy/nds/gfx/video.hpp"
#include "nue_legacy/nds/input/input.hpp"
#include "nue_legacy/nds/net/wireless.hpp"
#include "nue_legacy/nds/system/console.hpp"

namespace nue::legacy::nds {

struct TitleConfig {
    std::vector<uint8_t> image;                 // the card
    std::string save_path;                      // of NUE's virtual file system; empty: nothing is kept
    d3d11x::Gpu* gpu = nullptr;                 // null: no picture is shown (tests read picture())
    bool sound = true;                          // through nue_legacy/host_sound
    lcd::Layout layout;
    InputSource* input = nullptr;               // null: NUE's input, touches on the lower picture
    Air* air = nullptr;                         // null: nobody near
    Clock* clock = nullptr;                     // null: the host's
    UserSettings user;
    SaveKind save = SaveKind::Guess;
    MachineConfig machine;
};
class Title {
public:
    // `modules`: both programs, their auto-load blocks and all overlays.
    static std::unique_ptr<Title> create(TitleConfig config, std::span<const arm::A32Module* const> modules, std::string* error);
    virtual ~Title() = default;                 // writes the save
    virtual void run_frame() = 0;
    virtual Console& console() = 0;
    virtual std::span<const uint32_t> picture(uint32_t screen) const = 0;
};

}  // namespace nue::legacy::nds
