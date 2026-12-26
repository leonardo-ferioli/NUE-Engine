// The Nintendo DS put together: registers, interrupts, timers, DMA, the queue between the processors, BIOS calls, the card and its save chip, the devices of the serial bus,
// around the pieces of parts.hpp.
#pragma once
#include "nue_legacy/nds/bridge/machine.hpp"
#include "nue_legacy/nds/loader/card.hpp"

namespace nue::legacy::nds {

enum class SaveKind : uint8_t { Guess, None, Eeprom512, Eeprom8K, Eeprom64K, Eeprom128K, Fram32K, Flash256K, Flash512K, Flash1M, Flash8M };

// What the firmware's menu stores about the owner of the console.
struct UserSettings {
    std::u16string nickname = u"NUE", message;
    uint8_t language = 1;                       // 0 Japanese, 1 English, 2 French, 3 German, 4 Italian, 5 Spanish
    uint8_t color = 0, birth_month = 1, birth_day = 1;
    std::array<uint8_t, 6> mac = {0x00, 0x09, 0xBF, 0x12, 0x34, 0x56};
};
// Seconds since 1970, in local time. Tests have one that stands still.
struct Clock { virtual ~Clock() = default; virtual int64_t local_time() = 0; };

struct ConsoleConfig {
    const Card* card = nullptr;                 // stays while the console exists
    VideoUnit* video = nullptr;
    SoundUnit* sound = nullptr;
    InputSource* input = nullptr;
    SerialDevice* touch = nullptr;              // nds/input: the touch controller, which asks `input`
    WirelessUnit* wireless = nullptr;
    Clock* clock = nullptr;
    UserSettings user;
    SaveKind save = SaveKind::Guess;
    std::vector<uint8_t> save_data;
    MachineConfig machine;
};

class Console {
public:
    static std::unique_ptr<Console> create(const ConsoleConfig& config);
    virtual ~Console() = default;
    virtual Machine& machine() = 0;             // attach the modules before the first run_frame()
    virtual void reset() = 0;                   // the state that the firmware leaves, and start
    virtual void run_frame() = 0;               // to the next vertical blank
    virtual uint64_t frames() const = 0;
    virtual std::span<const uint8_t> save_data() const = 0;
    virtual bool save_changed() = 0;
};

}  // namespace nue::legacy::nds
