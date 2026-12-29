// The protocol: who has a number, what he hears, and when the place is free again.
#include "disc_services.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::dreamcast::system::bootrom {

DiscServices::DiscServices(machine::Bus& bus, gdrom::Unit& unit, const BootRomSettings& settings)
    : bus_(bus), unit_(unit), settings_(settings), event_([this](uint64_t) { happens(); }) { init(); }
DiscServices::~DiscServices() { bus_.clock().cancel(event_); }

void DiscServices::init() {
    bus_.clock().cancel(event_);
    if (request_.state == State::reading || request_.state == State::streaming || request_.state == State::closing) unit_.end_read(fad_);
    request_ = {};
    piece_ = {};
    sector_.clear();
    piece_ended_ = pio_due_ = calling_ = false;
    pio_call_ = {};
    form_ = {};
    mode_[0] = 0x2000;
    mode_[1] = 1024;
    mode_[2] = gdrom::kUser;
    unit_.reset();
}

int32_t DiscServices::send(uint32_t command, const uint32_t parameters[4]) {
    if (request_.state != State::free && request_.state != State::aborted) return 0;
    request_ = {};
    request_.id = last_id_ = last_id_ == INT32_MAX ? 1 : last_id_ + 1;
    request_.command = command;
    std::copy_n(parameters, 4, request_.p);
    request_.state = State::queued;
    return request_.id;
}

GuestCall DiscServices::serve() {
    if (request_.state == State::queued) run();
    else look();
    if (!pio_due_ || calling_) return {};
    pio_due_ = false;
    calling_ = true;
    return pio_call_;
}

void DiscServices::run() {
    if (needs_disc(request_.command)) {
        if (unit_.disc() && bus_.now() < unit_.turns_at()) return; // it goes on waiting
        if (const gdrom::Sense s = unit_.check(); !s.good()) return finish(s);
    }
    switch (request_.command) {
        case kReadPio: case kReadDma: return begin_read();
        case kStreamDma: case kStreamDmaEx: case kStreamPio: case kStreamPioEx: return begin_stream();
        default: finish(run_short());
    }
}

void DiscServices::finish(gdrom::Sense result) {
    bus_.clock().cancel(event_);
    if (request_.state == State::reading || request_.state == State::streaming || request_.state == State::closing) unit_.end_read(fad_);
    piece_.moving = false;
    request_.result = result;
    request_.state = State::done;
}

void DiscServices::happens() {
    if (request_.state == State::reading) read_piece();
    else if (request_.state == State::streaming && piece_.moving) move_piece();
}

int32_t DiscServices::check(int32_t id, uint32_t words[4]) {
    look();
    std::fill_n(words, 4, 0u);
    if (request_.state == State::free || id != request_.id) return kNothing;
    words[2] = request_.moved;
    switch (request_.state) {
        case State::queued: return kWorking;
        case State::reading:
            words[3] = request_.command == kReadDma;
            return kWorking;
        case State::streaming:
            words[3] = piece_.moving && request_.dma;
            return piece_.moving && !request_.dma ? kWorking : kStreaming;
        case State::closing:                                       // the processor has read the last piece: the program hears of the end the next time
            finish({});
            return kStreaming;
        case State::aborted:
            request_ = {};
            return kDone;
        default: break;
    }
    const gdrom::Sense result = request_.result;
    request_ = {};
    words[0] = result.key;
    words[1] = result.code | uint32_t(result.qualifier) << 8;
    return result.good() ? kDone : kFailed;
}

// The place is free at once. Libraries differ in what they do next: some send the next command, others ask first how this one ended, and both are right.
int32_t DiscServices::abort(int32_t id) {
    if (id <= 0 || id != request_.id || request_.state == State::free || request_.state == State::aborted) return -1;
    if (request_.state == State::reading) tell_of(request_.p[2], request_.moved);
    finish({});
    request_.state = State::aborted;
    pio_due_ = false;
    return 0;
}

int32_t DiscServices::drive_status(uint32_t words[2]) {
    words[0] = uint32_t(unit_.state());
    words[1] = called_gd_rom() ? gdrom::kTypeGdRom : unit_.type();
    return 0;
}

int32_t DiscServices::sector_mode(uint32_t words[4]) {
    if (words[0] == 1) {
        std::copy_n(mode_, 3, words + 1);
        return 0;
    }
    if (words[0] != 0) return -1;
    gdrom::Form form;
    switch (words[3]) {
        case 2048: break;
        case 2324: form = {24, 2324, false}; break;
        case 2336: form = {16, 2336, false}; break;
        case 2340: form = {12, 2340, false}; break;
        case 2352: form = {0, 2352, false}; break;
        default:
            if (!complained_mode_) nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "boot ROM: sectors of %u bytes (part %X, track %u) are not known: refused", unsigned(words[3]), unsigned(words[1]), unsigned(words[2]));
            complained_mode_ = true;
            return -1;
    }
    form_ = form;
    std::copy_n(words + 1, 3, mode_);
    return 0;
}

}  // namespace nue::legacy::dreamcast::system::bootrom
