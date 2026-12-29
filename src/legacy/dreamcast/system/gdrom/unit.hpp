// The mechanism: the disc and the lid, whether it turns, where the head is, reading and music. The registers (task_file) and the services of the boot ROM (../bootrom) both give it their orders; it knows neither.
// Whatever can go wrong comes back as a Sense, the way the drive itself says it.
#pragma once

#include "audio.hpp"
#include "nue_legacy/dreamcast/system/gdrom.hpp"
#include "read_ahead.hpp"
#include "sector.hpp"

#include <cstdint>
#include <functional>

namespace nue::legacy::dreamcast::system::gdrom {

// What programs may ask of the drive for its reads. It is kept and given back; nothing here depends on it.
struct Mode {
    uint8_t speed = 0;                                             // 0: as fast as it can
    uint16_t standby = 180;                                        // seconds until it stops turning
    uint8_t flags = 0x19;                                          // read again after an error, correct it, and the same for form 2
    uint8_t retries = 8;
};

class Unit {
public:
    Unit(machine::Bus& bus, const GdDriveSettings& settings);
    Unit(const Unit&) = delete;
    Unit& operator=(const Unit&) = delete;

    machine::Bus& bus() { return bus_; }
    const GdDriveSettings& settings() const { return settings_; }
    uint64_t bus_time(uint64_t bytes) const { return settings_.instant || !settings_.bus_rate ? 0 : bytes * kClock / settings_.bus_rate; }

    // ---- disc and lid
    void put(GdDisc* disc, bool changed);
    void open_lid();
    void ask_to_open();                                            // on_open_request
    void reset();
    bool lid_open() const { return open_; }
    GdDisc* disc() const { return open_ ? nullptr : disc_; }
    uint8_t type() const { return disc() ? type_ : 0; }
    unsigned discs() const { return discs_; }                      // how often a disc was put in or taken out: for whoever remembers something about one
    std::function<void()> on_open_request;

    // ---- what a command finds
    Sense check();                                                 // before a command that needs the disc: is there one, and is it still the same. A change is told once
    uint64_t turns_at() const { return turns_at_; }                // until then it only gets up to speed
    GdDriveState state();
    uint32_t fad();                                                // where it is: of the music, of a scan, or of the last sector that was read
    Mode mode;

    // ---- reading. It ends the music
    Sense begin_read(uint32_t fad, uint32_t count, const Form& form);
    uint64_t ready(uint32_t fad) const { return ahead_.ready(fad); }                            // when this sector of the read is in the drive's memory
    Sense read_sector(uint32_t fad, const Form& form, uint8_t* out);
    void end_read(uint32_t next);                                  // it is over; `next` would have been the next sector

    // ---- music
    Audio& audio() { return audio_; }
    void samples(int16_t* stereo, uint32_t frames);
    Sense play(uint32_t first, uint32_t end, uint32_t repeats);
    Sense play_tracks(uint32_t first, uint32_t last, uint32_t repeats);
    void pause();
    void go_on();
    void stop();                                                   // the disc stands still
    Sense seek(uint32_t fad);
    Sense scan(bool backwards, uint32_t speed);                    // speed 0: that of the settings
    // 0x11 playing, 0x12 paused, 0x13 ended, 0x14 could not go on, 0x15 nothing to say
    uint8_t audio_code();

private:
    void wake();                                                   // makes it turn when it stands still
    uint32_t scan_place(bool* over = nullptr) const;
    void end_scan();
    void look();                                                   // a scan that has reached its end is over

    machine::Bus& bus_;
    const GdDriveSettings settings_;
    GdDisc* disc_ = nullptr;
    uint8_t type_ = 0;
    unsigned discs_ = 0;
    bool open_ = false, changed_ = false, still_ = false, reading_ = false;
    uint64_t turns_at_ = 0;
    uint32_t head_ = kFirst;
    ReadAhead ahead_;
    Audio audio_;
    struct Scan {
        bool on = false, backwards = false;
        uint32_t speed = 1, from = 0, limit = 0;
        uint64_t since = 0;
    };
    Scan scan_;
};

}  // namespace nue::legacy::dreamcast::system::gdrom
