// A list is made of entries. The first word of each says what it is:
//   bit 31       the last one
//   bits 17, 16  port
//   bits 10-8    0 a frame; 2 the light gun gets the wires; 3 reset; 4 the light gun gives them back; 7 nothing
//   bits 7-0     of a frame: words after its first one
// Only a frame has more: a word with the address for the answer, and the frame itself. It is wrong to believe that every entry has an address: programs put several of one word in a row, and lists end in words that
// nobody cleared.
#include "maple.hpp"

#include "nue_legacy/machine/endian.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::holly {

namespace {
constexpr uint32_t kNobody = 0xFFFFFFFF;                           // what is written in place of an answer
constexpr uint32_t kAround = 3;                                    // bytes: a frame begins with a pattern, and ends with a check and a pattern
uint32_t turned(uint32_t v) { return v << 24 | (v & 0xFF00u) << 8 | (v >> 8 & 0xFF00u) | v >> 24; }
}  // namespace

Maple::Maple(Wiring& wiring) : wiring_(wiring), event_([this](uint64_t when) { step(when); }) {}
Maple::~Maple() { wiring_.bus.clock().cancel(event_); }

void Maple::reset() {
    wiring_.bus.clock().cancel(event_);
    running_ = last_ = waits_for_blank_ = used_up_ = false;
    words_ = 0;
    give_back_the_bus();
}

void Maple::enable(uint32_t value) {
    Registers& r = wiring_.registers;
    r[kMdEn] = value & 1;
    if ((value & 1) || !running_) return;                          // switched off in the middle: no more answers, and no end
    wiring_.bus.clock().cancel(event_);
    running_ = waits_for_blank_ = false;
    words_ = 0;
    r[kMdSt] = 0;
    give_back_the_bus();
}

void Maple::start(uint32_t value) {
    Registers& r = wiring_.registers;
    if (!(value & 1) || running_) return;
    if (!(r[kMdEn] & 1)) return r.refused(kMdSt, 0, "SB_MDEN is 0");
    if (r[kMdtSel] & 1) return r.refused(kMdSt, 1, "SB_MDTSEL leaves the start to the vertical blank");
    begin();
}

void Maple::allow_again(uint32_t value) {
    if (value & 1) used_up_ = false;
}

// The line for the end of the vertical blank. It starts a list, and ends one that waits for the light gun: by then the gun has seen the whole picture.
void Maple::blank_over() {
    Registers& r = wiring_.registers;
    if (waits_for_blank_) finish();
    if (!(r[kMdEn] & 1) || !(r[kMdtSel] & 1) || used_up_) return;
    if (running_) return wiring_.bus.raise(kMapleVBlankOver);
    if (r[kMsys] >> 12 & 1) used_up_ = true;
    begin();
}

void Maple::begin() {
    Registers& r = wiring_.registers;
    running_ = true;
    last_ = false;
    words_ = 0;
    at_ = r[kMdStar];
    r[kMdSt] = 1;
    step(wiring_.bus.now());
}

// What was on the wires has arrived; then entries, up to the next one that takes time.
void Maple::step(uint64_t when) {
    Registers& r = wiring_.registers;
    if (words_) answer();
    if (last_) {
        if (guns_) waits_for_blank_ = true;
        else finish();
        return;
    }
    uint64_t time = 0;
    while (!last_ && !time && !words_)
        if (!entry(time)) return;
    r[kMtxDad] = at_;
    wiring_.bus.clock().at(event_, when + std::max<uint64_t>(time, 1));
}

bool Maple::entry(uint64_t& time) {
    const uint32_t window = wiring_.registers[kMdApro];
    if (room(window, at_) < 4) return fail();
    const uint32_t head = word(at_), port = head >> 16 & 3, pattern = head >> 8 & 7, words = (head & 0xFF) + 1;
    last_ = head >> 31;
    at_ += 4;
    switch (pattern) {
        case 0: break;
        case 2:
            guns_ = uint8_t(guns_ | 1u << port);
            if (wiring_.maple) wiring_.maple->light_gun(port, true);
            time = sending(1);
            return true;
        case 3: time = sending(1); return true;                    // controllers keep nothing that a reset would clear for the program
        case 4:
            guns_ = uint8_t(guns_ & ~(1u << port));
            if (wiring_.maple) wiring_.maple->light_gun(port, false);
            return true;
        case 7: return true;
        default: wiring_.registers.refused(kMdSt, 2, "a list has an entry of a kind that does not exist; it is taken for one word"); return true;
    }

    if (room(window, at_) < 4 + 4 * words) return fail();
    to_ = word(at_) & 0x1FFFFFE0u;
    const bool lost = !room(window, to_);                          // the answer has nowhere to go. The device gets its frame, and the list goes on
    if (lost) wiring_.bus.raise(kErrorMaple);
    std::array<uint32_t, 256> frame;
    const bool turn = !(wiring_.registers[kMmSel] & 1);            // each word begins with the byte that goes out first, or ends with it
    for (uint32_t i = 0; i < words; ++i) {
        const uint32_t v = word(at_ + 4 + 4 * i);
        frame[i] = turn ? turned(v) : v;
    }
    at_ += 4 + 4 * words;
    time = sending(4 * words + kAround);
    words_ = wiring_.maple ? std::min<uint32_t>(wiring_.maple->exchange(port, frame.data(), words, reply_.data()), uint32_t(reply_.size())) : 0;
    if (words_) {
        time += time_of(4 * words_ + kAround, wiring_.settings.rates.maple_in);
        if (turn) for (uint32_t i = 0; i < words_; ++i) reply_[i] = turned(reply_[i]);
    } else {
        words_ = 1;
        reply_[0] = kNobody;
        time += uint64_t(wiring_.registers[kMsys] >> 16) * (kClock / 50000000);               // how long Holly waits for an answer, in steps of 20 ns
    }
    if (lost) words_ = 0;
    return true;
}

// The answer into memory: all of it, or nothing when it does not fit in what the program allows.
void Maple::answer() {
    Registers& r = wiring_.registers;
    const uint32_t bytes = 4 * words_;
    words_ = 0;
    if (room(r[kMdApro], to_) < bytes) return wiring_.bus.raise(kErrorMapleOverrun);
    uint8_t raw[4 * 256];
    for (uint32_t i = 0; i < bytes / 4; ++i) machine::store_le<uint32_t>(raw + 4 * i, reply_[i]);
    wiring_.bus.write_block(to_, raw, bytes);
    wiring_.bus.wrote_code(to_, bytes);
    r[kMrxDad] = to_;
    r[kMrxDbd] = to_ + bytes;
}

void Maple::finish() {
    running_ = waits_for_blank_ = false;
    wiring_.registers[kMdSt] = 0;
    give_back_the_bus();
    wiring_.bus.raise(kMapleDmaDone);
}

// The list itself leads out of what the program allows: that was all, and there is no end.
bool Maple::fail() {
    running_ = false;
    wiring_.registers[kMdSt] = 0;
    give_back_the_bus();
    wiring_.bus.raise(kErrorMaple);
    return false;
}

void Maple::give_back_the_bus() {
    for (unsigned port = 0; port < 4; ++port)
        if ((guns_ >> port & 1) && wiring_.maple) wiring_.maple->light_gun(port, false);
    guns_ = 0;
}

uint32_t Maple::word(uint32_t address) { return uint32_t(wiring_.bus.read(address, 4)); }

uint64_t Maple::sending(uint32_t bytes) const {
    const uint32_t speed = wiring_.registers[kMsys] >> 8 & 3;      // 0: 2 Mbit/s, 1: half of it, 2 and 3: twice and four times
    const uint64_t rate = wiring_.settings.rates.maple_out;
    return time_of(bytes, speed == 0 ? rate : speed == 1 ? rate / 2 : rate << (speed - 1));
}

}  // namespace nue::legacy::dreamcast::system::holly
