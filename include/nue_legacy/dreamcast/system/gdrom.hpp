// The disc drive of the Dreamcast: the disc that lies in it, how long it takes to read, the music it plays by itself, its lid, and its registers at 0x005F7000.
//
//   GdDrive drive(*machine);                                               anything that is a machine::Bus
//   drive.set_disc(disc.get());                                            dreamcast/loader opens it. As it lies there when the console is switched on
//   machine->devices().add(0x005F7000, GdDrive::kBytes, drive, "disc drive");                  after Holly, whose range is around it
//   holly.set_gd(&drive);                                                  Holly's transfer asks it for bytes (GdData)
//   sound_chip.set_cd(&drive);                                             and the sound chip for samples (CdAudio)
//   drive.open_lid();  drive.close_lid(second_disc.get());                 what a person does. The program is told that the disc is another one
//
// Nearly every program uses it through the services of the boot ROM (bootrom.hpp), which work on the same drive. The registers are for the few that talk to it themselves.
// Everything that takes time takes the console's: where the music is follows from the clock, so a run without the sound's files is the same run.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace nue::legacy::dreamcast::system {

struct GdDriveSettings {
    uint32_t rate = 1800000;                                       // bytes of data a second that come from the disc, in sectors of 2048
    uint32_t bus_rate = 13300000;                                  // bytes a second from the drive's buffer to memory: the console's bus for it has 16 bits
    uint32_t buffer = 128 * 1024;                                  // bytes of its own memory: it reads on while the program does something else, until this is full
    uint32_t seek_microseconds = 20000;                            // to a place that does not come next
    uint32_t spin_up_microseconds = 1000000;                       // after the lid was closed, or the disc was stopped. A disc that set_disc() puts there turns already
    bool instant = false;                                          // reading, seeking and turning take no time at all. Music does
    uint32_t scan_speed = 8;                                       // how much faster than music a scan goes
    uint32_t sound_slack = 4410;                                   // samples that the sound chip may be ahead or behind of the clock before the music jumps to where it should be
};

enum class GdDriveState : uint8_t { busy, paused, standby, playing, seeking, scanning, open, empty, retry, error };               // as programs get it, 0 to 9

struct GdDriveStatus {                                             // for a program that shows it, and for tests
    GdDriveState state = GdDriveState::empty;
    uint8_t type = 0;                                              // 0x00 audio CD, 0x10 CD-ROM, 0x20 the same with sectors of mode 2, 0x80 GD-ROM
    uint32_t fad = 150;                                            // where it is
    uint8_t track = 0;
    uint8_t repeats = 0;                                           // still to come; 15: for ever
};

namespace gdrom { class Unit; }

class GdDrive final : public machine::Device, public CdAudio, public GdData {
public:
    static constexpr uint32_t kBytes = 0x100;
    explicit GdDrive(machine::Bus& bus, const GdDriveSettings& settings = {});
    ~GdDrive() override;                                           // before the bus
    GdDrive(const GdDrive&) = delete;
    GdDrive& operator=(const GdDrive&) = delete;

    // ---- the disc, which belongs to the caller and has to live until another one is there or the lid is open. Null: none
    void set_disc(GdDisc* disc);                                   // it was there from the start: nobody is told of a change
    GdDisc* disc() const;                                          // null while the lid is open
    void open_lid();                                               // whatever goes on ends with an error
    void close_lid(GdDisc* disc);
    void on_open_request(std::function<void()> action);            // a program asks for the lid to be opened. The console's own has no motor: it is up to who sits there
    GdDriveStatus status() const;

    void reset();                                                  // the console's reset: registers, music, settings; the disc stays

    // ---- CdAudio, GdData
    void cd_samples(int16_t* stereo, uint32_t frames) override;
    uint32_t dma_read(uint8_t* out, uint32_t bytes) override;

    // ---- machine::Device
    uint64_t read(uint32_t address, unsigned bytes) override;
    void write(uint32_t address, uint64_t value, unsigned bytes) override;

    gdrom::Unit& unit();                                           // the mechanism itself: for the services of the boot ROM
    const GdDriveSettings& settings() const;

private:
    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace nue::legacy::dreamcast::system
