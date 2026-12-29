// The flash memory of the Dreamcast: 128 KiB at 0x00200000 where the console keeps what survives without a battery. Where it was sold, its number, its language, the settings that people made, and what games put there.
//
//   FlashSettings settings;
//   settings.region = FlashRegion::europe;  settings.broadcast = FlashBroadcast::pal;
//   Flash flash(settings);                                                 made new, from settings
//   if (!saved.empty()) flash.load(saved);                                 or as it was kept in a file
//   flash.on_change([&] { keep(flash.bytes()); });
//   machine.devices().add(0x00200000, Flash::kBytes, flash, "flash memory");
//
// A program asks the boot ROM for it (bootrom.hpp); as a device it is the chip itself, with the commands that write and erase it. Writing only turns ones into zeros. Erasing turns a whole partition into ones.
// Three of the five partitions are made of blocks: a list that only grows, where the last block with a number is the one that counts.
#pragma once

#include "nue_legacy/machine/device.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace nue::legacy::dreamcast::system {

enum class FlashRegion : uint8_t { japan, america, europe };
enum class FlashLanguage : uint8_t { japanese, english, german, french, spanish, italian };
enum class FlashBroadcast : uint8_t { ntsc, pal, pal_m, pal_n };

struct FlashSettings {
    FlashRegion region = FlashRegion::america;                     // where the console was sold: programs compare it with what their disc allows
    FlashLanguage language = FlashLanguage::english;
    FlashBroadcast broadcast = FlashBroadcast::ntsc;               // the television: 60 or 50 pictures a second
    bool mono = false;
    bool starts_by_itself = true;                                  // a disc that lies in the console when it is switched on
    uint32_t date = 0;                                             // when somebody last set the clock: seconds since 1950. 0: nobody ever did
    std::array<uint8_t, 8> console_id = {0x4E, 0x55, 0x45, 0x00, 0x00, 0x00, 0x00, 0x01};              // every console has another one. This one is nobody's
    bool operator==(const FlashSettings&) const = default;
};

struct FlashPartition {
    uint32_t offset = 0, bytes = 0;
    bool blocks = false;                                           // made of blocks
};

class Flash final : public machine::Device {
public:
    static constexpr uint32_t kBytes = 0x20000;
    static constexpr uint32_t kBlockData = 60;                     // bytes of a block that are its owner's
    enum Partition : unsigned { kFactory, kReserved, kSettings, kGames, kOther, kPartitions };

    explicit Flash(const FlashSettings& settings = {});
    Flash(const Flash&) = delete;
    Flash& operator=(const Flash&) = delete;

    // ---- in and out. An image is all of the 128 KiB
    bool load(std::span<const uint8_t> image);                     // false when that is no flash memory of this console: then nothing changes. A partition whose head is damaged is made new, and the log says so
    bool save(std::span<uint8_t> image) const;                     // false when there is no room for it
    std::span<const uint8_t> bytes() const { return bytes_; }
    void on_change(std::function<void()> action) { changed_ = std::move(action); }              // after each operation that changed something

    // ---- what is in it
    FlashSettings settings() const;
    void set_settings(const FlashSettings& settings);              // also what programs cannot change

    // ---- as the boot ROM offers it to programs
    static const FlashPartition* partition(unsigned number);       // null: there is none
    bool fetch(uint32_t offset, uint8_t* out, uint32_t count) const;                            // false beyond the end
    bool program(uint32_t offset, const uint8_t* in, uint32_t count);                           // ones turn into zeros, never back. False beyond the end, and in the factory's partition, which is protected
    bool erase(uint32_t offset);                                   // the partition that begins there. False when none does, or it is the factory's

    // ---- blocks: a number and 60 bytes. False when the partition has none
    bool last_block(unsigned partition, uint16_t number, uint8_t data[kBlockData]) const;       // the last one with this number whose check value is right. False: there is none
    bool add_block(unsigned partition, uint16_t number, const uint8_t data[kBlockData]);      // behind the others. False when it is full
    uint32_t free_blocks(unsigned partition) const;
    bool compact(unsigned partition);                              // erases it and puts back the last block of each number: what a program does when it is full

    // ---- machine::Device: the chip
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

private:
    enum class Step : uint8_t { ready, first, second, program, erase, erase_first, erase_second, identify };
    bool clear(uint32_t offset, const uint8_t* in, uint32_t count);                             // the bits that are zero in `in`. True when one of them was a one
    void head(unsigned number);                                    // erases a partition of blocks and writes its first one
    bool has_head(unsigned number) const;
    uint32_t used(const FlashPartition& p) const;
    void tell() { if (changed_) changed_(); }

    std::vector<uint8_t> bytes_;
    std::function<void()> changed_;
    Step step_ = Step::ready;
    bool complained_ = false;
};

}  // namespace nue::legacy::dreamcast::system
