// Sectors to memory: whole reads, which come by themselves, and streams, whose pieces the program asks for one by one. Both take the time that the drive and the bus between it and memory take.
#include "disc_services.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast::system::bootrom {

void DiscServices::put(uint32_t address, const uint8_t* bytes, uint32_t count) {
    if (address >> 26 == 0x1F && write_inside) write_inside(address, bytes, count);             // the cache as memory
    else bus_.write_block(physical(address), bytes, count);
}

void DiscServices::put_word(uint32_t address, uint32_t value) {
    const uint8_t bytes[4] = {uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24)};
    put(address, bytes, 4);
}

void DiscServices::tell_of(uint32_t address, uint32_t bytes) { if (bytes && address >> 26 != 0x1F) bus_.wrote_code(physical(address), bytes); }

// ---------------------------------------------------------------------------------------------------- whole reads: {FAD, sectors, address, 0}
void DiscServices::begin_read() {
    fad_ = request_.p[0];
    left_ = request_.p[1];
    if (!left_) return finish({});
    if (const gdrom::Sense s = unit_.begin_read(fad_, left_, form_); !s.good()) return finish(s);
    request_.state = State::reading;
    started_ = bus_.now();
    if (!unit_.settings().instant) return arm_read();
    while (request_.state == State::reading) read_piece();
}

void DiscServices::arm_read() {
    const uint32_t count = std::min(left_, std::max(settings_.sectors_at_once, 1u));
    bus_.clock().at(event_, std::max({unit_.ready(fad_ + count - 1), started_ + unit_.bus_time(uint64_t(request_.moved) + uint64_t(count) * form_.bytes), bus_.now() + 1}));
}

void DiscServices::read_piece() {
    uint8_t sector[gdrom::kWhole];
    for (uint32_t i = 0; i < std::max(settings_.sectors_at_once, 1u) && left_; ++i) {
        if (const gdrom::Sense s = unit_.read_sector(fad_, form_, sector); !s.good()) {
            tell_of(request_.p[2], request_.moved);
            return finish(s);
        }
        put(request_.p[2] + request_.moved, sector, form_.bytes);
        request_.moved += form_.bytes;
        ++fad_;
        --left_;
    }
    if (left_) {
        if (!unit_.settings().instant) arm_read();
        return;
    }
    tell_of(request_.p[2], request_.moved);
    const bool dma = request_.command == kReadDma;
    finish({});
    if (dma) bus_.raise(kGdDmaDone);
}

// ---------------------------------------------------------------------------------------------------- streams: {FAD, sectors}
void DiscServices::begin_stream() {
    fad_ = request_.p[0];
    left_ = request_.p[1];
    request_.stream = true;
    request_.dma = request_.command == kStreamDma || request_.command == kStreamDmaEx;
    if (!left_) return finish({});
    if (const gdrom::Sense s = unit_.begin_read(fad_, left_, form_); !s.good()) return finish(s);
    request_.state = State::streaming;
    stream_left_ = uint64_t(left_) * form_.bytes;
    sector_.clear();
    sector_at_ = 0;
    piece_ = {};
}

int32_t DiscServices::transfer(int32_t id, uint32_t address, uint32_t bytes, bool dma) {
    look();
    if (request_.state != State::streaming || id != request_.id || dma != request_.dma || piece_.moving || bytes > stream_left_ || (dma && !bytes)) return -1;
    if (!bytes) return 0;
    const uint32_t kept = uint32_t(sector_.size()) - sector_at_, sectors = bytes > kept ? (bytes - kept + form_.bytes - 1) / form_.bytes : 0;
    piece_ = {true, address, bytes, std::max(sectors ? unit_.ready(fad_ + sectors - 1) : 0, bus_.now() + unit_.bus_time(bytes))};
    if (!dma) return 0;                                            // the processor moves it when the program lets the ROM work
    if (unit_.settings().instant) move_piece();
    else bus_.clock().at(event_, std::max(piece_.when, bus_.now() + 1));
    return 0;
}

int32_t DiscServices::check_transfer(int32_t id, uint32_t* left, bool dma) {
    look();
    *left = 0;
    if (id <= 0 || id != request_.id || !request_.stream || dma != request_.dma) return -1;
    if (request_.state == State::streaming || request_.state == State::closing) {
        *left = uint32_t(std::min<uint64_t>(stream_left_, UINT32_MAX));
        return piece_.moving;
    }
    return request_.state == State::done && request_.result.good() ? 0 : -1;                  // over, and the program has not asked how it ended
}

void DiscServices::look() {
    if (request_.state == State::streaming && piece_.moving && !request_.dma && bus_.now() >= piece_.when) move_piece();
}

void DiscServices::move_piece() {
    uint32_t done = 0;
    while (done < piece_.bytes) {
        if (sector_at_ == sector_.size()) {
            sector_.resize(form_.bytes);
            sector_at_ = 0;
            if (const gdrom::Sense s = unit_.read_sector(fad_, form_, sector_.data()); !s.good()) {
                tell_of(piece_.address, done);
                return finish(s);
            }
            ++fad_;
            --left_;
        }
        const uint32_t count = std::min(piece_.bytes - done, uint32_t(sector_.size()) - sector_at_);
        put(piece_.address + done, sector_.data() + sector_at_, count);
        sector_at_ += count;
        done += count;
        request_.moved += count;
    }
    piece_.moving = false;
    stream_left_ -= done;
    tell_of(piece_.address, done);
    const bool last = stream_left_ == 0;
    if (request_.dma) {
        piece_ended_ = true;
        if (last) finish({});
        bus_.raise(kGdDmaDone);
        return;
    }
    if (last) request_.state = State::closing;
    else pio_due_ = settings_.calls_after_pieces && pio_call_.function;
}

GuestCall DiscServices::dma_ended(uint32_t function, uint32_t argument) {
    bus_.write(0x005F6900, 1u << kGdDmaDone, 4);                   // Holly's flag
    if (!piece_ended_) return {};
    piece_ended_ = false;
    return {function, argument};
}

}  // namespace nue::legacy::dreamcast::system::bootrom
