// The Wii's system for a game: the chips it shares with the GameCube, and the devices of IOS that every program opens: titles (/dev/es), files (/dev/fs and paths),
// the disc (/dev/di), power and reset (/dev/stm), and the settings of the console.
#pragma once
#include "nue_legacy/dol/loader/disc.hpp"
#include "nue_legacy/dol/system/chips.hpp"
#include "nue_legacy/wii/bridge/guest.hpp"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::wii {

struct Settings {
    uint32_t language = 1;                      // 0 Japanese, 1 English, 2 German, 3 French, 4 Spanish, 5 Italian, 6 Dutch
    bool wide = true, pal = false, sixty_hertz = true, progressive = true, rumble = true, sensor_bar_top = false, stereo = true;
    std::string nickname = "NUE", area = "USA";
    std::vector<std::array<uint8_t, 6>> remotes;                                // the paired ones: wii/input gives their addresses
};
std::vector<uint8_t> make_sysconf(const Settings& settings);                    // /shared2/sys/SYSCONF, 0x4000 bytes
std::array<uint8_t, 0x100> make_setting_txt(const Settings& settings);

struct SystemDesc {
    dol::Disc* disc = nullptr;
    uint64_t title = 0;                         // from the tmd; 0: made of the disc's game code
    std::string nand;                           // a folder of NUE's virtual file system that holds the flash memory's files
    Settings settings;
    bool instant_disc = false;
    std::function<void(std::string_view)> print;
    std::function<void()> on_exit;              // the game shut the console down, went back to its menu, or started another title
};
class System {
public:
    static std::unique_ptr<System> create(Guest& guest, const SystemDesc& desc, std::string* error);
    virtual ~System() = default;
    virtual dol::ProcessorInterface& processor() = 0;
    virtual dol::VideoInterface& video() = 0;
    virtual dol::ExpansionInterface& expansion() = 0;
    virtual void press_power() = 0;             // how a port closes a game: it saves and calls shutdown
    virtual void press_reset() = 0;
};

}  // namespace nue::legacy::wii
