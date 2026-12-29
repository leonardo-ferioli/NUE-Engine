// The packet commands of the drive: twelve bytes, and what comes of them. How the bytes travel is the task file's business.
#pragma once

#include "unit.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::dreamcast::system::gdrom {

inline constexpr uint32_t kPacketBytes = 12;

struct Answer {
    enum class Kind : uint8_t { done, gives, takes, reads };
    Kind kind = Kind::done;
    Sense sense;                                                   // done
    std::vector<uint8_t> bytes;                                    // gives
    uint32_t wants = 0;                                            // takes: bytes from the program, for took()
    uint32_t fad = 0, count = 0;                                   // reads: these sectors; Unit::begin_read was not called yet
    Form form;
};

class Packets {
public:
    explicit Packets(Unit& unit) : unit_(unit) {}

    Answer run(const uint8_t packet[kPacketBytes]);
    Sense took(const std::vector<uint8_t>& bytes);                 // what the last command wanted has come
    Sense last;                                                    // how the last command ended: "request error" tells it, and forgets it
    void reset();

private:
    Answer done(Sense s) { Answer a; a.sense = s; return a; }
    Answer gives(const uint8_t* bytes, uint32_t have, uint32_t offset, uint32_t wanted);         // the part of an answer that the program asked for
    Answer status(const uint8_t* p);
    Answer play(const uint8_t* p);
    Answer seek(const uint8_t* p);
    Answer read(const uint8_t* p, bool second);
    void mode_bytes(uint8_t out[32]) const;

    Unit& unit_;
    uint32_t mode_offset_ = 0;
    uint32_t complained_[8] = {};                                  // a bit for each command number that the log has already
};

// What the drive says of itself after "request mode", behind the ten bytes that a program can change; "identify" has the same things in its own form.
void identify(uint8_t out[80]);

// The part of a sector that the bits of a read command choose. False: these parts do not lie together, or that kind of sector was not asked for.
bool form_of(const uint8_t sector[kWhole], bool audio, unsigned expected, unsigned parts, Form* form, Sense* why);

}  // namespace nue::legacy::dreamcast::system::gdrom
