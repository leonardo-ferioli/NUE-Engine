// What is behind the card slot, the serial bus of the ARM7 and the pins of the clock chip.
#pragma once
#include "nue_legacy/nds/system/console.hpp"
#include "unit.hpp"

#include <memory>

namespace nue::legacy::nds {

class SaveChip {                                // EEPROM, FRAM or flash on the card's own serial bus (AUXSPI)
public:
    static std::unique_ptr<SaveChip> create(SaveKind kind, std::vector<uint8_t> data);      // kind Guess: from the first commands and the size of the data
    virtual ~SaveChip() = default;
    virtual uint8_t transfer(uint8_t out, bool last) = 0;
    virtual std::span<const uint8_t> data() const = 0;
    virtual bool changed() = 0;
};
// AUXSPICNT, AUXSPIDATA, ROMCTRL, the 8 bytes of the command, the data word at 0x04100010. Commands B7 and B8 and the ones of the start: decrypted, in main data mode.
std::unique_ptr<Unit> create_card_slot(Board& board, const Card& card, SaveChip& save);
// SPICNT and SPIDATA: power management, firmware flash, touch controller, microphone. `touch` may be null.
std::unique_ptr<Unit> create_serial_bus(Board& board, SerialDevice* power, SerialDevice* firmware, SerialDevice* touch);
std::unique_ptr<SerialDevice> create_power_management(InputSource* input);
std::unique_ptr<SerialDevice> create_firmware(const UserSettings& user);                    // a flash of 256 KiB that the layer writes itself: header, wireless calibration, two copies of the user settings
std::vector<uint8_t> user_settings_block(const UserSettings& user);                         // 0x70 bytes, as the firmware leaves them at 0x027FFC80
std::unique_ptr<Unit> create_clock_chip(Board& board, Clock& clock);                        // 0x04000138: Seiko S-35180, by its three pins
Clock& host_clock();

}  // namespace nue::legacy::nds
