// Nothing yet: the package nds-card puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "card.hpp"

namespace nue::legacy::nds {
namespace {
struct StandingClock final : Clock { int64_t local_time() override { return 0; } };
}  // namespace

std::unique_ptr<SaveChip> SaveChip::create(SaveKind, std::vector<uint8_t>) { return nullptr; }
std::unique_ptr<Unit> create_card_slot(Board&, const Card&, SaveChip&) { return nullptr; }
std::unique_ptr<Unit> create_serial_bus(Board&, SerialDevice*, SerialDevice*, SerialDevice*) { return nullptr; }
std::unique_ptr<SerialDevice> create_power_management(InputSource*) { return nullptr; }
std::unique_ptr<SerialDevice> create_firmware(const UserSettings&) { return nullptr; }
std::vector<uint8_t> user_settings_block(const UserSettings&) { return std::vector<uint8_t>(0x70); }
std::unique_ptr<Unit> create_clock_chip(Board&, Clock&) { return nullptr; }
Clock& host_clock() {
    static StandingClock clock;
    return clock;
}
}  // namespace nue::legacy::nds
