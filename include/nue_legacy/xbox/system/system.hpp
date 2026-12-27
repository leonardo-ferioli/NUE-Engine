// The kernel of the Xbox for a recompiled title. It provides every export the title imports, over the bridge; no code of the console is involved.
//
//   system::SystemConfig config;  config.disc = "data:";  config.hard_disk = "save:xbox/";      // folders of NUE's virtual file system
//   system::System kernel(bridge, config);                                                      // before bridge.load()
#pragma once
#include "nue_legacy/xbox/bridge/bridge.hpp"

#include <array>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::xbox::system {

class Kernel;

// What the console's settings, its owner and its cables would say. The defaults are a console sold in North America, in English, on a television that takes everything.
struct SystemConfig {
    // ---- files, as paths of NUE's virtual file system that end in ':' or '/'
    std::string disc = "data:";                                     // D: the title's disc, extracted; read only
    std::string hard_disk = "save:xbox/";                           // Partition1 (E:, with T: and U: in it), Partition2 (C:), and the caches in folders of these names
    std::string executable = "default.xbe";                         // the running one, on the disc: XeImageFileName. With a '\\' in front: a whole path of the console's

    // ---- the settings memory (ExQueryNonVolatileSetting). What a title saves there is in `settings.txt` of the hard disk's folder and holds as long as the value here does
    // not change: a host program that changes one has the last word
    uint32_t language = 1;                                          // 1 English 2 Japanese 3 German 4 French 5 Spanish 6 Italian 7 Korean 8 Chinese 9 Portuguese
    uint32_t video = 0x001F0000;                                    // widescreen, 720p, 1080i, 480p, letterbox: bits as in the settings memory
    uint32_t audio = 0;                                             // 0 stereo, 1 mono, 2 surround, | 0x10000 AC-3, | 0x20000 DTS
    uint32_t av_region = 0x00400100;                                // NTSC-M at 60 Hz. 0x00400200 NTSC-J, 0x00800300 PAL
    uint32_t game_region = 1;                                       // 1 North America, 2 Japan, 4 the rest. A title for another region does not start
    uint32_t av_pack = 4;                                           // 1 standard 2 RFU 3 SCART 4 HDTV 5 VGA 6 S-Video
    int32_t time_zone_minutes = 0;                                  // of the console's clock against UTC, west positive, as Windows says it
    std::array<uint8_t, 6> ethernet_address = {0x00, 0x50, 0xF2, 0x00, 0x00, 0x01};
    std::string serial = "000000000000";
    // Keys of the console and of the title's publisher. NUE has none: zeros, unless the host program supplies them. Saves signed with zeros are good on this port only.
    std::array<uint8_t, 16> eeprom_key{}, hard_disk_key{}, signature_key{}, lan_key{};
    std::array<uint8_t, 256> alternate_signature_keys{};             // 16 keys of 16 bytes
    std::array<uint8_t, 284> public_key{};                           // of whoever signed the title: an RSA key as the console keeps it

    // ---- what the title asks the console to do
    // HalReturnToFirmware: `launch` is the path of the executable the title wants to start next (XLaunchNewImage), or empty when it just ends. The run ends after it.
    // The path is as the title wrote it, `\Device\CdRom0;level2.xbe`: next_title() of launch.hpp says which file that is. `reason`: 0 stop or switch off, 1 start again,
    // 2 start again quickly, which is how another executable is started, 3 the same for a debugger, 4 after a fatal error.
    std::function<void(uint32_t reason, const std::string& launch)> on_exit = {};
    // The page a title leaves for the executable it launches (4096 bytes, LaunchDataPage), before on_exit. The next System gets it as `launch_data`.
    std::function<void(std::span<const uint8_t> page)> on_launch_data = {};
    std::vector<uint8_t> launch_data = {};                          // empty: the console was switched on. A page of type 3 has a command line from byte 1024 on
    // AvSetDisplayMode: what the display shows from now on. The host program hands it to gfx::Nv2a::set_display; the picture's address goes to the chip's own register.
    std::function<void(uint32_t width, uint32_t height, uint32_t pitch, uint32_t format)> on_display_mode = {};
    // The pictures per second of that mode, 50 or 60, before on_display_mode and when it changes: the chip has its rate from GfxConfig::refresh.
    std::function<void(uint32_t hertz)> on_refresh_rate = {};
    // DbgPrompt: what somebody at the debugger would type. Null: nobody answers.
    std::function<std::string(const std::string& prompt)> on_prompt = {};

    // ---- the network controller's cable
    std::function<uint32_t()> link_state = {};                      // PhyGetLinkState: net::Ethernet::link_state. Null: there is no cable
};

class System {
public:
    System(Bridge& bridge, SystemConfig config = {});
    ~System();
    Kernel& kernel() { return *kernel_; }                           // src/legacy/xbox/system/kernel.hpp: for this module and its tests

private:
    std::unique_ptr<Kernel> kernel_;
};

}  // namespace nue::legacy::xbox::system
