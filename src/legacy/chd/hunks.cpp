#include "libchdr_config.h"

#include <cstdint>
#include <cstdio>
#include <libchdr/chd.h>
#undef MIN
#undef MAX

#include "hunks.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::chd {
namespace {

// More than chdman makes (1 MiB), and little enough that a damaged header does not ask for the machine's memory.
constexpr uint32_t kLargestHunk = 16u << 20;
constexpr uint32_t kLargestRecord = 64u << 10;                     // texts, and the 2380 bytes of the oldest table of tracks
constexpr uint32_t kMostRecords = 400;                             // 99 tracks and their sessions, and what somebody added

std::string name_of(uint32_t codec) {
    std::string name;
    for (int shift = 24; shift >= 0; shift -= 8) {
        const char c = char(codec >> shift & 0xFF);
        name += c >= 0x20 && c < 0x7F ? c : '?';
    }
    return name;
}

// The codecs that the header names: a file of version 5 says them in letters.
std::string codecs_of(const std::string& path) {
    chd_header header{};
    if (chd_read_header(path.c_str(), &header) != CHDERR_NONE) return "";
    std::string names;
    for (const uint32_t codec : header.compression)
        if (codec) names += (names.empty() ? "" : ", ") + name_of(codec);
    return names;
}

std::string explain(chd_error error, const std::string& path) {
    switch (error) {
        case CHDERR_FILE_NOT_FOUND: return "cannot open " + path;
        case CHDERR_INVALID_DATA: return path + ": not a compressed disc image, or its header is damaged";
        case CHDERR_UNSUPPORTED_VERSION: return path + ": a compressed disc image of a version that is not known";
        case CHDERR_INVALID_FILE:
        case CHDERR_READ_ERROR: return path + ": the image is cut short, or its header is damaged";
        case CHDERR_DECOMPRESSION_ERROR: return path + ": the table of the image's hunks is damaged";
        case CHDERR_REQUIRES_PARENT:
            return path + ": the image keeps only what is different from another one, its parent, and such images are not supported (chdman copy makes a complete one of both)";
        case CHDERR_UNSUPPORTED_FORMAT: return path + ": the image is compressed with a codec that is not known, among: " + codecs_of(path);
        case CHDERR_CODEC_ERROR: return path + ": the length of the image's hunks does not fit its codecs (" + codecs_of(path) + ")";
        default: return path + ": " + chd_error_string(error);
    }
}

}  // namespace

std::string Record::text() const { return std::string(bytes.begin(), std::find(bytes.begin(), bytes.end(), uint8_t(0))); }

Hunks::Hunks(_chd_file* file, const std::string& path, uint32_t cached) : file_(file), path_(path), slots_(std::max(cached, 1u)) {
    const chd_header* header = chd_get_header(file);
    hunk_bytes_ = header->hunkbytes;
    unit_bytes_ = header->unitbytes;
    hunk_count_ = header->totalhunks;
    logical_bytes_ = header->logicalbytes;
}

Hunks::~Hunks() { chd_close(file_); }

std::unique_ptr<Hunks> Hunks::open(const std::string& path, uint32_t cached, std::string* error) {
    const auto fail = [&](const std::string& message) { if (error) *error = message; return nullptr; };
    chd_file* file = nullptr;
    if (const chd_error e = chd_open(path.c_str(), CHD_OPEN_READ, nullptr, &file); e != CHDERR_NONE) return fail(explain(e, path));
    std::unique_ptr<Hunks> hunks(new Hunks(file, path, cached));
    if (hunks->hunk_bytes_ > kLargestHunk) return fail(path + ": hunks of " + std::to_string(hunks->hunk_bytes_) + " bytes: the image's header is damaged");
    if (hunks->unit_bytes_ > hunks->hunk_bytes_ || hunks->hunk_bytes_ % hunks->unit_bytes_)
        return fail(path + ": hunks of " + std::to_string(hunks->hunk_bytes_) + " bytes do not hold whole sectors of " + std::to_string(hunks->unit_bytes_));
    if (uint64_t(hunks->hunk_count_) * hunks->hunk_bytes_ < hunks->logical_bytes_) return fail(path + ": the image has fewer hunks than its length needs");
    if (!hunks->references_end(error) || !hunks->read_records(error)) return nullptr;
    return hunks;
}

bool Hunks::read_records(std::string* error) {
    for (uint32_t index = 0;; ++index) {
        Record record;
        uint32_t length = 0;
        uint8_t flags = 0;
        chd_error e = chd_get_metadata(file_, CHDMETATAG_WILDCARD, index, &flags, 0, &length, &record.tag, &flags);
        if (e == CHDERR_METADATA_NOT_FOUND) return true;
        if (e == CHDERR_NONE) {
            record.bytes.resize(std::min(length, kLargestRecord));
            if (!record.bytes.empty()) e = chd_get_metadata(file_, CHDMETATAG_WILDCARD, index, record.bytes.data(), uint32_t(record.bytes.size()), &length, &record.tag, &flags);
        }
        if (e != CHDERR_NONE || index >= kMostRecords) {
            if (error) *error = path_ + ": the records that describe the image are damaged";
            return false;
        }
        records_.push_back(std::move(record));
    }
}

// A hunk may be the same as an earlier one, and libchdr follows such references one inside the other, as deep as they go. chdman names the first hunk that has the bytes, so there is one step; a file that was made to
// be thousands of steps deep would end the program's stack.
bool Hunks::references_end(std::string* error) {
    constexpr uint8_t kSelfV5 = 5, kSelfV34 = 4;
    constexpr int kMostSteps = 8;
    const chd_header* header = chd_get_header(file_);
    std::vector<uint32_t> same(hunk_count_, kNone);
    if (header->version == 5 && header->mapentrybytes == 12) {
        for (uint32_t n = 0; n < hunk_count_; ++n) {
            const uint8_t* entry = header->rawmap + size_t(n) * 12;                      // kind, 3 bytes of length, 6 of place, 2 of checksum
            if (entry[0] == kSelfV5) same[n] = uint32_t(entry[6]) << 24 | uint32_t(entry[7]) << 16 | uint32_t(entry[8]) << 8 | entry[9];
        }
    } else if (header->version == 3 || header->version == 4) {
        const std::unique_ptr<std::FILE, int (*)(std::FILE*)> file(std::fopen(path_.c_str(), "rb"), std::fclose);
        uint8_t entry[16];                                                               // 8 bytes of place, 4 of checksum, 3 of length, kind
        if (!file || std::fseek(file.get(), long(header->length), SEEK_SET)) { if (error) *error = explain(CHDERR_READ_ERROR, path_); return false; }
        for (uint32_t n = 0; n < hunk_count_; ++n) {
            if (std::fread(entry, 1, sizeof entry, file.get()) != sizeof entry) { if (error) *error = explain(CHDERR_READ_ERROR, path_); return false; }
            if ((entry[15] & 15) == kSelfV34) same[n] = uint32_t(entry[4]) << 24 | uint32_t(entry[5]) << 16 | uint32_t(entry[6]) << 8 | entry[7];
        }
    }
    for (uint32_t n = 0; n < hunk_count_; ++n) {
        uint32_t at = n;
        for (int step = 0; same[at] < at; ++step) {                                      // a reference forwards is refused by libchdr when the hunk is read
            if (step == kMostSteps) { if (error) *error = explain(CHDERR_DECOMPRESSION_ERROR, path_); return false; }
            at = same[at];
        }
    }
    return true;
}

const uint8_t* Hunks::hunk(uint32_t number) {
    if (number >= hunk_count_) return nullptr;
    Slot* oldest = &slots_[0];
    for (Slot& slot : slots_) {
        if (slot.number == number) { slot.used = ++clock_; return slot.bytes.data(); }
        if (slot.used < oldest->used) oldest = &slot;
    }
    oldest->number = kNone;
    oldest->used = 0;
    oldest->bytes.assign(hunk_bytes_, 0);                          // some damaged tables make libchdr succeed without a byte written
    if (const chd_error e = chd_read(file_, number, oldest->bytes.data()); e != CHDERR_NONE) {
        if (reported_ != number) nue_log_write(NUE_LOG_ERROR, "chd", nullptr, 0, "%s: hunk %u of %u is damaged and cannot be read (%s)", path_.c_str(), number, hunk_count_, chd_error_string(e));
        reported_ = number;
        return nullptr;
    }
    oldest->number = number;
    oldest->used = ++clock_;
    return oldest->bytes.data();
}

}  // namespace nue::legacy::chd
