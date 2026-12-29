// The boot ROM's functions for the disc without the processor: one request at a time, with a number, and what each question about it answers. The functions that the program calls (calls_disc.cpp) read its registers and
// memory, and call the guest where one of these says so. bootrom/README.md describes the protocol; research: dreamcast.md 5.1.
#pragma once

#include "nue_legacy/dreamcast/system/bootrom.hpp"

#include "gdrom/unit.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace nue::legacy::dreamcast::system::bootrom {

enum Command : uint32_t {
    kCheckLicence = 2, kRawPacket = 4, kReadPio = 16, kReadDma, kToc, kToc2, kPlayTracks, kPlaySectors, kPause, kRelease, kInit, kAbortDma, kOpenLid, kSeek, kStreamDma, kNop, kGetMode, kSetMode, kScan, kStop, kSubcode,
    kSession, kStatus, kStreamPio, kStreamDmaEx, kStreamPioEx, kVersion,
};
enum Answer : int32_t { kFailed = -1, kNothing = 0, kWorking = 1, kDone = 2, kStreaming = 3 };                       // to "check command"

struct GuestCall {                                                 // a function that the program named
    uint32_t function = 0, argument = 0;
    bool operator==(const GuestCall&) const = default;
};

class DiscServices {
public:
    DiscServices(machine::Bus& bus, gdrom::Unit& unit, const BootRomSettings& settings);
    ~DiscServices();
    DiscServices(const DiscServices&) = delete;
    DiscServices& operator=(const DiscServices&) = delete;

    // Memory that no bus has (the processor's cache): who can write there.
    std::function<void(uint32_t address, const uint8_t* bytes, uint32_t count)> write_inside;

    // ---- the functions, by the number that programs use
    int32_t send(uint32_t command, const uint32_t parameters[4]);                               // 0. A number, or 0: there is a request already
    int32_t check(int32_t id, uint32_t words[4]);                                               // 1. An Answer
    GuestCall serve();                                                                          // 2. What the program has to be called back with now. When that is over: called()
    void called() { calling_ = false; }
    void init();                                                                                // 3, 9
    int32_t drive_status(uint32_t words[2]);                                                    // 4
    GuestCall dma_ended(uint32_t function, uint32_t argument);                                  // 5. The same function, when a piece has come since the last time
    int32_t transfer(int32_t id, uint32_t address, uint32_t bytes, bool dma);                   // 6, 12
    int32_t check_transfer(int32_t id, uint32_t* left, bool dma);                               // 7, 13
    int32_t abort(int32_t id);                                                                  // 8
    int32_t sector_mode(uint32_t words[4]);                                                     // 10
    void pio_callback(uint32_t function, uint32_t argument) { pio_call_ = {function, argument}; }                    // 11

    static unsigned parameters_of(uint32_t command);                                            // how many words a command has
    unsigned unknown() const { return unknown_; }

private:
    enum class State : uint8_t { free, queued, reading, streaming, closing, done, aborted };
    struct Request {
        State state = State::free;
        int32_t id = 0;
        uint32_t command = 0;
        uint32_t p[4] = {};
        gdrom::Sense result;
        uint32_t moved = 0;                                        // bytes that came to memory
        bool stream = false, dma = false;
    };
    struct Piece {
        bool moving = false;
        uint32_t address = 0, bytes = 0;
        uint64_t when = 0;                                         // it is there
    };

    // ---- disc_services.cpp
    void happens();
    void finish(gdrom::Sense result);
    void run();                                                    // the command that waits
    // ---- disc_reading.cpp
    void begin_read();
    void arm_read();
    void read_piece();
    void begin_stream();
    void look();                                                   // a piece for the processor whose time has come
    void move_piece();
    void tell_of(uint32_t address, uint32_t bytes);                // code may have come
    void put(uint32_t address, const uint8_t* bytes, uint32_t count);
    void put_word(uint32_t address, uint32_t value);
    // ---- disc_commands.cpp: those that are over at once
    static bool needs_disc(uint32_t command);
    gdrom::Sense run_short();
    gdrom::Sense contents(uint32_t area, uint32_t buffer);
    gdrom::Sense request_status();
    bool called_gd_rom();                                          // a CD that says so of itself

    machine::Bus& bus_;
    gdrom::Unit& unit_;
    const BootRomSettings& settings_;
    machine::Event event_;
    Request request_;
    int32_t last_id_ = 0;
    bool calling_ = false;                                         // the program's function runs: it may use the ROM, but is not called from within itself
    gdrom::Form form_;
    uint32_t mode_[3] = {};                                        // of sectors, as the program gave it: part, kind of track, bytes
    uint32_t fad_ = 0, left_ = 0;                                  // sectors that were not read yet
    uint64_t started_ = 0;
    uint64_t stream_left_ = 0;                                     // bytes that the program has not got yet
    std::vector<uint8_t> sector_;                                  // of a stream, and how far it was given
    uint32_t sector_at_ = 0;
    Piece piece_;
    bool piece_ended_ = false, pio_due_ = false;
    GuestCall pio_call_;
    unsigned described_ = 0;                                       // for which disc (Unit::discs) `says_gd_rom_` was read
    bool says_gd_rom_ = false;
    unsigned unknown_ = 0;
    uint64_t complained_ = 0;                                      // a bit for each command
    bool complained_mode_ = false;
};

}  // namespace nue::legacy::dreamcast::system::bootrom
