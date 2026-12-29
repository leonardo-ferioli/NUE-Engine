#include "task_file.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::dreamcast::system::gdrom {

namespace {
enum : uint32_t { kControl = 0x18, kData = 0x80, kError = 0x84, kReason = 0x88, kSector = 0x8C, kCountLow = 0x90, kCountHigh = 0x94, kSelect = 0x98, kStatus = 0x9C };
constexpr uint8_t kNoInterrupts = 0x02, kResetBit = 0x04, kSecondDrive = 0x10, kByTransfer = 0x01;
}  // namespace

TaskFile::TaskFile(Unit& unit) : unit_(unit), packets_(unit), event_([this](uint64_t when) { happens(when); }) { signature(); }
TaskFile::~TaskFile() { unit_.bus().clock().cancel(event_); }

void TaskFile::drop() {
    unit_.bus().clock().cancel(event_);
    end_read();
    bytes_.clear();
    at_ = 0;
    piece_ = left_ = 0;
    phase_ = Phase::idle;
}

void TaskFile::end_read() {
    if (reading_) unit_.end_read(fad_);
    reading_ = false;
}

void TaskFile::signature() {
    status_ = kReady | kSeekDone;
    error_ = 1;                                                    // the drive found nothing wrong with itself
    reason_ = 1;
    count_ = 0xEB14;
    select_ = 0xA0;
    counted_ = false;
}

void TaskFile::reset() {
    drop();
    packets_.reset();
    unit_.bus().lower(kGdRom);
    control_ = features_ = 0;
    signature();
}

void TaskFile::raise() { if (!(control_ & kNoInterrupts)) unit_.bus().raise(kGdRom); }

void TaskFile::unknown(uint32_t offset, bool write) {
    if (complained_[write]) return;
    complained_[write] = true;
    nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "disc drive: %s 005F70%02X, where it has no register", write ? "a write to" : "a read of", unsigned(offset & 0xFF));
}

// ---------------------------------------------------------------------------------------------------- the program's side
uint32_t TaskFile::read(uint32_t offset, unsigned bytes) {
    switch (offset & 0xFF) {
        case kControl: return select_ & kSecondDrive ? 0 : status_;                             // looks, and leaves the interrupt
        case kData: {
            const uint32_t low = data_out();
            return bytes == 4 ? low | uint32_t(data_out()) << 16 : bytes == 1 ? low & 0xFF : low;
        }
        case kError: return error_;
        case kReason: return reason_;
        case kSector: return uint32_t(unit_.type() | uint8_t(unit_.state()));
        case kCountLow: return count_ & 0xFF;
        case kCountHigh: return count_ >> 8;
        case kSelect: return select_;
        case kStatus:
            unit_.bus().lower(kGdRom);
            return select_ & kSecondDrive ? 0 : status_;           // there is only one
        default: unknown(offset, false); return 0;
    }
}

void TaskFile::write(uint32_t offset, uint32_t value, unsigned bytes) {
    switch (offset & 0xFF) {
        case kControl:
            if ((value & kResetBit) && !(control_ & kResetBit)) reset();
            control_ = uint8_t(value);
            break;
        case kData:
            data_in(uint16_t(value));
            if (bytes == 4) data_in(uint16_t(value >> 16));
            break;
        case kError: features_ = uint8_t(value); break;
        case kReason: break;                                       // how a "set features" wants its transfers: they are all as fast as the bus
        case kSector: break;
        case kCountLow: count_ = uint16_t((count_ & 0xFF00) | (value & 0xFF)); counted_ = true; break;
        case kCountHigh: count_ = uint16_t((count_ & 0xFF) | (value & 0xFF) << 8); counted_ = true; break;
        case kSelect: select_ = uint8_t(value); break;
        case kStatus:
            if (!(select_ & kSecondDrive)) command(uint8_t(value));
            break;
        default: unknown(offset, true);
    }
}

void TaskFile::command(uint8_t code) {
    drop();
    unit_.bus().lower(kGdRom);
    limit_ = counted_ ? count_ & 0xFFFEu : 0u;                     // 0 is 65536, which is none, too
    counted_ = false;
    error_ = 0;
    status_ = kReady | kSeekDone;
    switch (code) {
        case 0xA0:
            phase_ = Phase::packet;
            bytes_.reserve(kPacketBytes);
            status_ = kReady | kSeekDone | kDataRequest;
            reason_ = kIsCommand;
            break;                                                 // no interrupt
        case 0xA1: {
            uint8_t all[80];
            identify(all);
            bytes_.assign(all, all + sizeof all);
            offer();
            break;
        }
        case 0x08:
            packets_.reset();
            unit_.reset();
            signature();
            status_ = 0;
            break;
        case 0x90:
            error_ = 1;
            raise();
            break;
        case 0xEF: raise(); break;
        case 0xEC:                                                 // "identify" of a device without packets: the way to find out that this is another one
            signature();
            [[fallthrough]];
        case 0x00:
            error_ = uint8_t(packets_.last.key << 4 | kAborted);
            status_ = kReady | kSeekDone | kCheck;
            raise();
            break;
        default:
            nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "disc drive: command %02X is not known: the program is told so", code);
            packets_.last = sense::kUnknownCommand;
            error_ = uint8_t(sense::kUnknownCommand.key << 4 | kAborted);
            status_ = kReady | kSeekDone | kCheck;
            raise();
    }
}

uint16_t TaskFile::data_out() {
    if (phase_ != Phase::gives || !piece_) return 0xFFFF;
    const uint16_t value = uint16_t(bytes_[at_] | (at_ + 1 < bytes_.size() ? bytes_[at_ + 1] << 8 : 0));
    at_ += 2;
    piece_ = piece_ > 2 ? piece_ - 2 : 0;
    if (piece_) return value;
    if (at_ < bytes_.size()) offer();
    else if (left_) prepare();
    else finish({});
    return value;
}

void TaskFile::data_in(uint16_t value) {
    if (phase_ != Phase::packet && phase_ != Phase::takes) return;
    bytes_.push_back(uint8_t(value));
    bytes_.push_back(uint8_t(value >> 8));
    if (phase_ == Phase::packet) {
        if (bytes_.size() >= kPacketBytes) packet();
    } else if (bytes_.size() >= piece_) {
        bytes_.resize(piece_);
        finish(packets_.took(bytes_));
    }
}

// ---------------------------------------------------------------------------------------------------- the drive's
void TaskFile::packet() {
    uint8_t p[kPacketBytes];
    std::copy_n(bytes_.begin(), kPacketBytes, p);
    bytes_.clear();
    Answer a = packets_.run(p);
    if (a.kind == Answer::Kind::reads) {
        if (a.sense = unit_.begin_read(a.fad, a.count, a.form); !a.sense.good()) a.kind = Answer::Kind::done;
    }
    switch (a.kind) {
        case Answer::Kind::done: return finish(a.sense);
        case Answer::Kind::gives:
            bytes_ = std::move(a.bytes);
            at_ = 0;
            return offer();
        case Answer::Kind::takes:
            phase_ = Phase::takes;
            piece_ = a.wants;
            count_ = uint16_t(a.wants);
            reason_ = 0;
            status_ = kReady | kSeekDone | kDataRequest;
            return raise();
        case Answer::Kind::reads:
            fad_ = a.fad;
            left_ = a.count;
            form_ = a.form;
            reading_ = true;
            if (!(features_ & kByTransfer)) return prepare();
            phase_ = Phase::transfer;
            status_ = kBusy;
            reason_ = kToHost;
            return;
    }
}

void TaskFile::offer() {
    piece_ = uint32_t(std::min<size_t>(bytes_.size() - at_, in_a_piece()));
    count_ = uint16_t(piece_);
    reason_ = kToHost;
    status_ = kReady | kSeekDone | kDataRequest;
    phase_ = Phase::gives;
    raise();
}

// Sectors for the data register: as many as go into one piece and into the drive's memory. They are read when the disc has brought the last of them.
void TaskFile::prepare() {
    phase_ = Phase::waits;
    status_ = kBusy;
    const uint32_t wanted = std::max<uint32_t>(std::min(in_a_piece() / form_.bytes, unit_.settings().buffer / kUser), 1), count = std::min(left_, wanted);
    bytes_.resize(count);                                          // how many, until they are there
    unit_.bus().clock().at(event_, std::max(unit_.ready(fad_ + count - 1), unit_.bus().now() + 1));
}

void TaskFile::happens(uint64_t) {
    switch (phase_) {
        case Phase::waits: {
            const uint32_t count = uint32_t(bytes_.size());
            bytes_.resize(size_t(count) * form_.bytes);
            at_ = 0;
            uint32_t good = 0;
            for (; good < count; ++good) {
                ending_ = unit_.read_sector(fad_, form_, bytes_.data() + size_t(good) * form_.bytes);
                if (!ending_.good()) break;
                ++fad_;
                --left_;
            }
            if (!ending_.good() && !good) return finish(ending_);
            bytes_.resize(size_t(good) * form_.bytes);             // what came before the bad one is given; the next time only the bad one is asked for
            return offer();
        }
        case Phase::transfer:                                      // Holly asks again when it hears of the drive. The program need not
            unit_.bus().raise(kGdRom);
            unit_.bus().lower(kGdRom);
            return;
        case Phase::ending: return finish(ending_);
        default: return;
    }
}

void TaskFile::finish(Sense s) {
    unit_.bus().clock().cancel(event_);
    end_read();
    phase_ = Phase::idle;
    bytes_.clear();
    at_ = 0;
    piece_ = left_ = 0;
    if (!s.good()) packets_.last = s;
    error_ = uint8_t(s.key << 4);
    status_ = uint8_t(kReady | kSeekDone | (s.good() ? 0 : kCheck));
    reason_ = kIsCommand | kToHost;
    raise();
}

void TaskFile::finish_soon(Sense s) {
    phase_ = Phase::ending;
    ending_ = s;
    unit_.bus().clock().after(event_, 1);
}

// ---------------------------------------------------------------------------------------------------- by transfer
uint32_t TaskFile::dma_read(uint8_t* out, uint32_t bytes) {
    if (phase_ != Phase::transfer) return 0;
    uint32_t given = 0;
    while (given < bytes) {
        if (at_ < bytes_.size()) {
            const uint32_t count = uint32_t(std::min<size_t>(bytes - given, bytes_.size() - at_));
            std::memcpy(out + given, bytes_.data() + at_, count);
            at_ += count;
            given += count;
            continue;
        }
        if (!left_ || unit_.ready(fad_) > unit_.bus().now()) break;
        bytes_.resize(form_.bytes);
        at_ = 0;
        if (const Sense s = unit_.read_sector(fad_, form_, bytes_.data()); !s.good()) {
            finish_soon(s);
            return given;
        }
        ++fad_;
        --left_;
    }
    if (!left_ && at_ >= bytes_.size()) finish_soon({});
    else if (given < bytes) {
        const uint32_t most = std::max<uint32_t>(unit_.settings().buffer / kUser, 1), wanted = (bytes - given + form_.bytes - 1) / form_.bytes;
        unit_.bus().clock().at(event_, std::max(unit_.ready(fad_ + std::min({left_, wanted, most}) - 1), unit_.bus().now() + 1));
    }
    return given;
}

}  // namespace nue::legacy::dreamcast::system::gdrom
