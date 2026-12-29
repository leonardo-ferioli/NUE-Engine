// Where the bytes of an image come from: a file, memory, a part of another source, a compressed image, a folder. Offsets have 64 bits.
#pragma once

#include "nue/storage.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::disc {

class Source {
public:
    virtual ~Source() = default;
    virtual uint64_t size() const = 0;
    // False when bytes that are there could not be read. Those beyond the end are zeros and no failure: an image may end in the middle of its last sector.
    bool read(uint64_t offset, void* out, size_t bytes);
protected:
    virtual bool get(uint64_t offset, uint8_t* out, size_t bytes) = 0;               // only what lies inside
};

// A file, with a buffer in front: discs are read in small pieces, mostly one after the other.
class FileSource final : public Source {
public:
    // Null with a message. `read_ahead`: the size of the buffer. All of it is filled when the reading goes on where it was; after a jump it is less.
    static std::unique_ptr<FileSource> open(const std::string& path, uint32_t read_ahead, std::string* error);
    ~FileSource() override;
    FileSource(const FileSource&) = delete;
    FileSource& operator=(const FileSource&) = delete;
    uint64_t size() const override { return size_; }
protected:
    bool get(uint64_t offset, uint8_t* out, size_t bytes) override;
private:
    FileSource(nue_file file, uint64_t size, uint32_t read_ahead) : file_(file), size_(size), buffer_(read_ahead) {}
    bool from_file(uint64_t offset, void* out, size_t bytes);
    nue_file file_;
    uint64_t size_;
    std::vector<uint8_t> buffer_;
    uint64_t begin_ = 0;                                           // what the buffer has: `filled_` bytes from here
    size_t filled_ = 0;
};

class MemorySource final : public Source {
public:
    explicit MemorySource(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
    uint64_t size() const override { return bytes_.size(); }
protected:
    bool get(uint64_t offset, uint8_t* out, size_t bytes) override;
private:
    std::vector<uint8_t> bytes_;
};

// `size` bytes of another source, from `begin`: the samples of a WAVE file.
class PartSource final : public Source {
public:
    PartSource(std::unique_ptr<Source> whole, uint64_t begin, uint64_t size) : whole_(std::move(whole)), begin_(begin), size_(size) {}
    uint64_t size() const override { return size_; }
protected:
    bool get(uint64_t offset, uint8_t* out, size_t bytes) override { return whole_->read(begin_ + offset, out, bytes); }
private:
    std::unique_ptr<Source> whole_;
    uint64_t begin_, size_;
};

// A small file at once: sheets, lists of subchannel sectors. False when it is not there, cannot be read or is longer than `most`.
bool read_small_file(const std::string& path, size_t most, std::vector<uint8_t>* out);

inline uint32_t little16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
inline uint32_t little32(const uint8_t* p) { return little16(p) | little16(p + 2) << 16; }
inline uint64_t little64(const uint8_t* p) { return little32(p) | uint64_t(little32(p + 4)) << 32; }

}  // namespace nue::legacy::disc
