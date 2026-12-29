// When a sector is there. The disc turns at a steady rate and the drive goes on reading while nobody asks, until its buffer is full: a program that reads one piece after the other gets each at once, or as fast as the
// disc turns. What does not come next has to be looked for. All of it is worked out from the time of the requests; nothing happens in between.
#pragma once

#include <cstdint>

namespace nue::legacy::dreamcast::system::gdrom {

class ReadAhead {
public:
    // Processor cycles for a sector and for a seek; how many sectors the buffer has.
    ReadAhead(uint64_t sector, uint64_t seek, uint32_t kept) : sector_(sector), seek_(seek), kept_(kept) {}

    // Somebody wants [fad, fad + count) now, or from `start` on when the disc does not turn before that.
    void ask(uint32_t fad, uint32_t count, uint64_t start);
    uint64_t ready(uint32_t fad) const { return zero_ + (uint64_t(fad - first_) + 1) * sector_; }                      // when this sector of the last request is in the buffer
    // The request ended before its last sector, at this one: what was read behind it stays.
    void end_at(uint32_t fad) { next_ = fad; }
    void leave() { reading_ = false; }                             // the head went away: music, a seek of the program, another disc

private:
    const uint64_t sector_, seek_;
    const uint32_t kept_;
    bool reading_ = false;
    uint32_t first_ = 0, next_ = 0;                                // sector `first_` began at `zero_`; what comes after the last request
    uint64_t zero_ = 0;
};

}  // namespace nue::legacy::dreamcast::system::gdrom
