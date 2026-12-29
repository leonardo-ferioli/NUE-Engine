#include "sort.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::holly {

namespace {
constexpr uint32_t kEndOfList = 1, kEndOfAll = 2;                  // in place of a block
constexpr uint32_t kTileAccelerator = 0x10000000;
}  // namespace

Sort::Sort(Wiring& wiring) : wiring_(wiring), event_([this](uint64_t when) { step(when); }) {}
Sort::~Sort() { wiring_.bus.clock().cancel(event_); }

void Sort::reset() {
    wiring_.bus.clock().cancel(event_);
    running_ = false;
}

void Sort::start(uint32_t value) {
    Registers& r = wiring_.registers;
    if (!(value & 1)) {
        reset();
        r[kSdSt] = 0;
        return;
    }
    if (running_) return;
    running_ = true;
    table_ = r[kSdStaw];
    entries_ = 0;
    link_ = kEndOfList;
    r[kSdSt] = 1;
    r[kSdDiv] = 0;
    step(wiring_.bus.now());
}

// The table's next entry becomes the link. False: the table is not in memory.
bool Sort::next_list() {
    Registers& r = wiring_.registers;
    const uint32_t width = r[kSdWlt] & 1 ? 4 : 2;
    const uint32_t address = table_ + entries_ * width;
    if (!in_main_memory(address)) return false;
    link_ = uint32_t(wiring_.bus.read(address, width));
    r[kSdDiv] = ++entries_;
    return true;
}

// Sends one piece of the lists. What they are is known only on the way, so the time for a piece passes after it: the end comes when the time for all of it has.
void Sort::step(uint64_t when) {
    Registers& r = wiring_.registers;
    if (link_ == kEndOfAll) {
        running_ = false;
        r[kSdSt] = 0;
        r[kSdStaw] = 0x08000000u | ((table_ + ((entries_ * (r[kSdWlt] & 1 ? 4 : 2) + 31) & ~31u)) & 0x07FFFFE0u);                  // it reads the table in blocks of 32 bytes
        wiring_.bus.raise(kSortDmaDone);
        return;
    }
    uint32_t bytes = 0;
    while (bytes < wiring_.settings.piece && link_ != kEndOfAll) {
        if (link_ == kEndOfList) {
            if (!next_list()) return fail();
            bytes += 4;
            continue;
        }
        const uint32_t block = 0x08000000u | ((r[kSdBaaw] + (r[kSdLas] & 1 ? link_ * 32 : link_)) & 0x07FFFFE0u);
        if (!in_main_memory(block)) return fail();
        const uint32_t units = uint32_t(wiring_.bus.read(block + 0x18, 4)) & 0xFF, count = (units ? units : 256) * 32;
        link_ = uint32_t(wiring_.bus.read(block + 0x1C, 4));
        carry(wiring_.bus, block, kTileAccelerator, count, true);
        bytes += count;
    }
    wiring_.bus.clock().at(event_, when + std::max<uint64_t>(time_of(bytes, wiring_.settings.rates.sort), 1));                  // a list may be a ring: then it goes on for ever, a piece at a time
}

void Sort::fail() {
    running_ = false;
    wiring_.registers[kSdSt] = 0;
    wiring_.bus.raise(kErrorSortCommand);
}

}  // namespace nue::legacy::dreamcast::system::holly
