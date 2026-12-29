#include "image/subchannel.hpp"

#include "image/paths.hpp"
#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::disc {
namespace {

void write_time(Position at, uint8_t* out) {
    out[0] = to_bcd(at.minute);
    out[1] = to_bcd(at.second);
    out[2] = to_bcd(at.frame);
}

void write_checksum(uint8_t* q, uint16_t sum) {
    q[10] = uint8_t(sum >> 8);
    q[11] = uint8_t(sum);
}

bool is_right(const uint8_t q[12]) { return q[0] != 0 && q_checksum(q) == (uint32_t(q[10]) << 8 | q[11]); }

}  // namespace

uint16_t q_checksum(const uint8_t q[12]) {                         // CRC-16, polynomial 1021, from 0; the disc has its complement
    uint32_t v = 0;
    for (int i = 0; i < 10; ++i) {
        v ^= uint32_t(q[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) v = (v << 1 ^ ((v & 0x8000) != 0 ? 0x1021u : 0u)) & 0xFFFF;
    }
    return uint16_t(~v);
}

void make_q(uint8_t control, uint8_t track, uint8_t index, uint32_t in_track, uint32_t sector, uint8_t out[12]) {
    out[0] = uint8_t(control << 4 | 1);                            // 1: the kind that tells the position
    out[1] = track == kLeadOut ? track : to_bcd(track);
    out[2] = to_bcd(index);
    write_time({uint8_t(in_track / 75 / 60), uint8_t(in_track / 75 % 60), uint8_t(in_track % 75)}, out + 3);
    out[6] = 0;
    write_time(position_of(sector), out + 7);
    write_checksum(out, q_checksum(out));
}

bool Subchannel::look_beside(const std::string& image, uint32_t read_ahead) {
    const std::string folder = folder_of(image), name = name_of(image);
    bool taken = false;
    if (const std::string path = find_beside(folder, with_extension(name, ".sbi")); !path.empty()) {
        std::vector<uint8_t> file;
        if (read_small_file(path, 1 << 20, &file) && read_sbi(file)) taken = true;
        else {
            differences_.clear();
            nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "%s is not a list of subchannel sectors (SBI), or is cut off: it is left out", path.c_str());
        }
    }
    if (const std::string path = find_beside(folder, with_extension(name, ".sub")); !path.empty()) {
        std::string error;
        std::unique_ptr<FileSource> file = FileSource::open(path, read_ahead, &error);
        if (file && file->size() == 0) return taken;               // some tools leave an empty one, which means nothing
        if (file && file->size() % kSubcodeBytes == 0 && use(std::move(file), 0, kSubcodeBytes)) taken = true;
        else nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "%s does not hold the 96 bytes of the subchannels of each sector: it is left out", path.c_str());
    }
    return taken;
}

bool Subchannel::use(std::shared_ptr<Source> source, uint64_t offset, uint32_t stride) {
    constexpr uint64_t kTried = 64;
    source_ = std::move(source);
    offset_ = offset;
    stride_ = stride;
    for (uint64_t sector = 0; sector < kTried && offset_ + sector * stride_ + kSubcodeBytes <= source_->size(); ++sector) {
        for (const bool interleaved : {false, true}) {
            uint8_t q[12];
            if (!read_subcode(sector, interleaved, q) || !is_right(q)) continue;
            interleaved_ = interleaved;
            return true;
        }
    }
    source_.reset();
    return false;
}

bool Subchannel::read_subcode(uint64_t sector, bool interleaved, uint8_t q[12]) {
    uint8_t bytes[kSubcodeBytes];
    const uint64_t at = offset_ + sector * stride_;
    if (at + kSubcodeBytes > source_->size() || !source_->read(at, bytes, sizeof bytes)) return false;
    if (!interleaved) {
        std::memcpy(q, bytes + 12, 12);
        return true;
    }
    std::memset(q, 0, 12);
    for (uint32_t i = 0; i < kSubcodeBytes; ++i) q[i / 8] = uint8_t(q[i / 8] | (bytes[i] >> 6 & 1) << (7 - i % 8));
    return true;
}

// "SBI" and 0. Then for each sector its time on the disc (three bytes in BCD), a format, and what Q says there: 1, the first ten bytes; 2, the time in the track; 3, the time on the disc.
bool Subchannel::read_sbi(const std::vector<uint8_t>& file) {
    if (file.size() < 4 || std::memcmp(file.data(), "SBI", 4) != 0) return false;
    for (size_t at = 4; at < file.size();) {
        if (file.size() - at < 4) return false;
        const uint8_t* entry = file.data() + at;
        const uint8_t format = entry[3];
        if (format < 1 || format > 3) return false;
        Difference d;
        d.from = format == 1 ? 0 : format == 2 ? 3 : 7;
        d.bytes = format == 1 ? 10 : 3;
        if (file.size() - at < size_t(4) + d.bytes) return false;
        std::copy_n(entry + 4, d.bytes, d.value.begin());
        const uint32_t time = (uint32_t(from_bcd(entry[0])) * 60 + from_bcd(entry[1])) * 75 + from_bcd(entry[2]);
        if (time < kLeadIn) return false;
        differences_[time - kLeadIn] = d;
        at += size_t(4) + d.bytes;
    }
    return true;
}

void Subchannel::apply(uint32_t sector, int64_t stored, uint8_t q[12]) {
    if (const auto found = differences_.find(sector); found != differences_.end()) {
        const Difference& d = found->second;
        std::copy_n(d.value.begin(), d.bytes, q + d.from);
        // The format has no room for the checksum. These sectors are listed because theirs is wrong on the disc: the drive passes over them and goes on reporting the one before.
        write_checksum(q, uint16_t(q_checksum(q) ^ 0x0080));
        return;
    }
    if (!source_ || stored < 0) return;
    uint8_t there[12];
    if (!read_subcode(uint64_t(stored), interleaved_, there)) return;
    if (std::any_of(there, there + 12, [](uint8_t v) { return v != 0; })) std::memcpy(q, there, 12);         // nothing at all: the tool did not read it
}

}  // namespace nue::legacy::disc
