#include "subchannel.hpp"

#include "nue/core.h"
#include "nue_legacy/disc/disc.hpp"

#include <cstring>
#include <filesystem>

namespace nue::legacy::chd {

uint16_t q_checksum(const uint8_t q[12]) {
    uint32_t v = 0;
    for (int i = 0; i < 10; ++i) {
        v ^= uint32_t(q[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) v = (v << 1 ^ (v & 0x8000 ? 0x1021u : 0u)) & 0xFFFF;
    }
    return uint16_t(~v);
}

namespace {
void write_time(disc::Position at, uint8_t* out) {
    out[0] = disc::to_bcd(at.minute);
    out[1] = disc::to_bcd(at.second);
    out[2] = disc::to_bcd(at.frame);
}
void write_checksum(uint8_t* q, uint16_t sum) { q[10] = uint8_t(sum >> 8); q[11] = uint8_t(sum); }
}  // namespace

void make_q(uint8_t control, uint8_t track, uint8_t index, uint32_t in_track, uint32_t sector, uint8_t out[12]) {
    out[0] = uint8_t(control << 4 | 1);
    out[1] = track == 0xAA ? track : disc::to_bcd(track);
    out[2] = disc::to_bcd(index);
    write_time({uint8_t(in_track / 75 / 60), uint8_t(in_track / 75 % 60), uint8_t(in_track % 75)}, out + 3);
    out[6] = 0;
    write_time(disc::position_of(sector), out + 7);
    write_checksum(out, q_checksum(out));
}

void q_of_raw(const uint8_t raw[96], uint8_t out[12]) {
    std::memset(out, 0, 12);
    for (int i = 0; i < 96; ++i) out[i / 8] = uint8_t(out[i / 8] | (raw[i] >> 6 & 1) << (7 - i % 8));
}

void SubchannelFile::look_beside(const std::string& image_path) {
    const std::filesystem::path image(image_path);
    const std::string sbi = std::filesystem::path(image).replace_extension(".sbi").string(), sub = std::filesystem::path(image).replace_extension(".sub").string();
    if (const std::unique_ptr<std::FILE, Close> file{std::fopen(sbi.c_str(), "rb")}) {
        if (read_sbi(file.get())) return;
        differences_.clear();
        nue_log_write(NUE_LOG_WARN, "chd", nullptr, 0, "%s is not an SBI file and is left out", sbi.c_str());
    }
    sub_.reset(std::fopen(sub.c_str(), "rb"));
    if (!sub_) return;
    const long bytes = std::fseek(sub_.get(), 0, SEEK_END) ? -1 : std::ftell(sub_.get());
    if (bytes <= 0 || bytes % 96) {
        sub_.reset();
        nue_log_write(NUE_LOG_WARN, "chd", nullptr, 0, "%s does not hold 96 bytes for each sector and is left out", sub.c_str());
        return;
    }
    sub_sectors_ = uint32_t(bytes / 96);
}

// "SBI" and 0; then for each sector its place on the disc (three bytes in BCD), a kind, and the bytes of Q that are not what they should be: 1, all ten; 2, the time in the track; 3, the time on the disc.
bool SubchannelFile::read_sbi(std::FILE* file) {
    uint8_t head[4];
    if (std::fread(head, 1, 4, file) != 4 || std::memcmp(head, "SBI", 4)) return false;
    while (const size_t got = std::fread(head, 1, 4, file)) {
        Difference d;
        d.kind = head[3];
        const size_t length = d.kind == 1 ? 10 : 3;
        if (got != 4 || d.kind < 1 || d.kind > 3 || std::fread(d.bytes.data(), 1, length, file) != length) return false;
        const uint32_t time = (uint32_t(disc::from_bcd(head[0])) * 60 + disc::from_bcd(head[1])) * 75 + disc::from_bcd(head[2]);
        if (time < disc::kLeadIn) return false;
        differences_[time - disc::kLeadIn] = d;
    }
    return true;
}

bool SubchannelFile::apply(uint32_t sector, uint8_t q[12]) {
    if (const auto found = differences_.find(sector); found != differences_.end()) {
        const Difference& d = found->second;
        if (d.kind == 1) std::memcpy(q, d.bytes.data(), 10);
        else std::memcpy(q + (d.kind == 2 ? 3 : 7), d.bytes.data(), 3);
        // The file has no checksums. What it is made for is that they are wrong in these sectors, so that a drive passes over them: psx-spx, "SBI (redump.org)".
        write_checksum(q, uint16_t(~q_checksum(q)));
        return true;
    }
    if (sector >= sub_sectors_) return false;
    uint8_t whole[24];                                             // channel P, then Q, one after the other
    if (std::fseek(sub_.get(), long(sector) * 96, SEEK_SET) || std::fread(whole, 1, sizeof whole, sub_.get()) != sizeof whole) return false;
    std::memcpy(q, whole + 12, 12);
    return true;
}

}  // namespace nue::legacy::chd
