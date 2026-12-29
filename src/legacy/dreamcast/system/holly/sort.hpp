// Sorted lists: translucent polygons that a program put in order by hanging them in lists, one for each step of depth. A table has the first block of each list. A block is a polygon as the tile accelerator takes it,
// with its length and the next block in two words that the accelerator does not look at.
#pragma once

#include "transfer.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

class Sort {
public:
    explicit Sort(Wiring& wiring);
    ~Sort();
    Sort(const Sort&) = delete;
    Sort& operator=(const Sort&) = delete;
    void reset();

    void start(uint32_t value);                                    // SB_SDST

private:
    void step(uint64_t when);
    bool next_list();
    void fail();

    Wiring& wiring_;
    machine::Event event_;
    bool running_ = false;
    uint32_t table_ = 0, entries_ = 0;                             // where the table is, and how many of its entries were read
    uint32_t link_ = 0;                                            // the next block as the lists name it, or one of the two words that are none
};

}  // namespace nue::legacy::dreamcast::system::holly
