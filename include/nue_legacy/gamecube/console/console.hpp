// A GameCube put together: every module of src/legacy/gamecube on one guest. What a port's main() starts from, and what the tests from end to end use.
#pragma once
#include "nue_legacy/gamecube/audio/audio.hpp"
#include "nue_legacy/gamecube/bridge/guest.hpp"
#include "nue_legacy/gamecube/gfx/gfx.hpp"
#include "nue_legacy/gamecube/input/input.hpp"
#include "nue_legacy/gamecube/loader/boot.hpp"
#include "nue_legacy/gamecube/net/net.hpp"
#include "nue_legacy/gamecube/system/system.hpp"

#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::gamecube {

struct RelCode { const ppc::PPCModule* code; std::vector<uint8_t> file; };       // a module of the game and what it was recompiled from
struct ConsoleDesc {
    dol::Disc* disc = nullptr;                          // or, for a program without one:
    std::vector<uint8_t> program;                       // a DOL
    const ppc::PPCModule* code = nullptr;
    std::vector<RelCode> modules;
    std::vector<dol::Guest::Name> symbols;              // the functions of the SDK that the bridge must replace
    BootOptions boot;
    SystemDesc system;                                  // its disc is filled in
    d3d11x::Gpu* gpu = nullptr;                         // null: nothing is drawn
    uint32_t scale = 1;
    dol::SoundSink* sound = nullptr;                    // null: NUE's mixer
    dol::PadSource* pads = nullptr;                     // null: NUE's gamepads
    bool broadband = false;                             // the Broadband Adapter in its place, with `net`
    NetDesc net;
    JoyBus* cables[4] = {};                             // a Game Boy Advance on that port instead of a controller
    dol::GuestDesc guest = guest_desc();
};
class Console {
public:
    static std::unique_ptr<Console> create(const ConsoleDesc& desc, std::string* error);
    virtual ~Console() = default;
    virtual dol::Guest& guest() = 0;
    virtual System& system() = 0;
    virtual dol::gx::Processor& graphics() = 0;
    virtual void run() = 0;                             // from the program's entry until it ends or stop()
    virtual void stop() = 0;                            // from any thread
};

}  // namespace nue::legacy::gamecube
