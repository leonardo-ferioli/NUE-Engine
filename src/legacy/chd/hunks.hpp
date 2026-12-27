// The file as MAME's format has it: hunks, pieces of a fixed length that are compressed one by one, and records that say what they are. hunks.cpp is the only file of the module that talks to libchdr.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct _chd_file;

namespace nue::legacy::chd {

constexpr uint32_t record_tag(const char (&name)[5]) { return uint32_t(uint8_t(name[0])) << 24 | uint32_t(uint8_t(name[1])) << 16 | uint32_t(uint8_t(name[2])) << 8 | uint8_t(name[3]); }

struct Record {
    uint32_t tag = 0;
    std::vector<uint8_t> bytes;
    std::string text() const;                                      // up to its first 0, which ends the text records
};

class Hunks {
public:
    // Null with a message. `cached`: how many hunks stay uncompressed in memory, at least 1.
    static std::unique_ptr<Hunks> open(const std::string& path, uint32_t cached, std::string* error);
    ~Hunks();
    Hunks(const Hunks&) = delete;
    Hunks& operator=(const Hunks&) = delete;

    uint32_t hunk_bytes() const { return hunk_bytes_; }
    uint32_t unit_bytes() const { return unit_bytes_; }            // of a sector as the image keeps it: 2448 for a CD (2352 and 96 of subcode), 2048 for a DVD
    uint64_t logical_bytes() const { return logical_bytes_; }
    const std::vector<Record>& records() const { return records_; }                 // in the order of the file

    // The bytes of a hunk until the next call; null beyond the end or when they are damaged, which the log says (once while the same hunk is asked for again).
    const uint8_t* hunk(uint32_t number);

private:
    static constexpr uint32_t kNone = 0xFFFFFFFF;
    struct Slot { uint32_t number = kNone; uint64_t used = 0; std::vector<uint8_t> bytes; };

    Hunks(_chd_file* file, const std::string& path, uint32_t cached);
    bool read_records(std::string* error);
    bool references_end(std::string* error);

    _chd_file* file_;
    std::string path_;
    uint32_t hunk_bytes_ = 0, unit_bytes_ = 0, hunk_count_ = 0;
    uint64_t logical_bytes_ = 0, clock_ = 0;
    uint32_t reported_ = kNone;
    std::vector<Record> records_;
    std::vector<Slot> slots_;
};

}  // namespace nue::legacy::chd
