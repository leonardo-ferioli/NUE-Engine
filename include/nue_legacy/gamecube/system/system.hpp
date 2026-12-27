// The GameCube's own part of the system: the disc drive's registers, and the set of chips a game needs, put on the bus in one call.
#pragma once
#include "nue_legacy/dol/bridge/guest.hpp"
#include "nue_legacy/dol/loader/disc.hpp"
#include "nue_legacy/dol/system/chips.hpp"

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace nue::legacy::gamecube {

// 0x0C006000: commands to the drive. Reads take the time of a drive (seek and transfer) in ticks of the clock, or none when `instant`.
class DiscInterface : public dol::Device {
public:
    static std::unique_ptr<DiscInterface> create(dol::Machine machine, dol::Disc* disc, bool instant);
    static constexpr uint32_t kBase = 0x0C006000, kBytes = 0x40;
    virtual void insert(dol::Disc* disc) = 0;                                  // null: the cover opens. Another disc: it opened and closed
    virtual bool stream(std::span<uint8_t> block) = 0;                         // the next bytes of the audio stream (commands 0xE1, 0xE2, 0xE4)
};

struct SystemDesc { dol::Disc* disc = nullptr; bool pal = false, instant_disc = false; dol::ConsoleSettings settings; std::string card_a, card_b; std::function<void(std::string_view)> print; };
class System {
public:
    static std::unique_ptr<System> create(dol::Guest& guest, const SystemDesc& desc, std::string* error);      // attached to the guest's bus until it goes
    virtual ~System() = default;
    virtual dol::ProcessorInterface& processor() = 0;
    virtual dol::VideoInterface& video() = 0;
    virtual dol::ExpansionInterface& expansion() = 0;
    virtual DiscInterface& disc() = 0;
};

}  // namespace nue::legacy::gamecube
