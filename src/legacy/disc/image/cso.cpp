// .cso: an image cut into blocks, each compressed by itself (Deflate without a wrapper) or kept as it is when that is shorter.
//   0  "CISO"
//   4  length of the header; many tools write 0. Not used
//   8  bytes of the whole image, 64 bits
//   16 bytes of a block
//   20 version: 0 and 1 are the same; 2 also has LZ4
//   21 by how many bits the offsets are shifted
//   24 one word for each block, and one for the end: bits 0 to 30 the offset in the file, bit 31 the block is not compressed
#include "image/forms.hpp"

#include "nue/core.h"

#include <zlib.h>

#include <algorithm>
#include <cstring>

namespace nue::legacy::disc {
namespace {

constexpr uint32_t kHeaderBytes = 24, kStored = 0x80000000u;
constexpr uint32_t kMostBlock = 16u << 20, kMostCached = 64u << 20;

class CsoSource final : public Source {
public:
    CsoSource(std::unique_ptr<Source> file, uint64_t size, uint32_t block_bytes, uint8_t shift, std::vector<uint32_t> index, uint32_t cached_blocks)
        : file_(std::move(file)), size_(size), block_bytes_(block_bytes), shift_(shift), index_(std::move(index)), blocks_(std::clamp(cached_blocks, 1u, kMostCached / block_bytes)) {}
    ~CsoSource() override { if (ready_) inflateEnd(&stream_); }
    CsoSource(const CsoSource&) = delete;
    CsoSource& operator=(const CsoSource&) = delete;
    uint64_t size() const override { return size_; }

    bool start() {
        ready_ = inflateInit2(&stream_, -15) == Z_OK;              // negative: no header and no checksum around the data
        return ready_;
    }
    // Every block has to lie in the file, one behind the other.
    bool check(std::string* error) const {
        const uint64_t first = kHeaderBytes + uint64_t(index_.size()) * 4, after_all = file_->size() + (uint64_t(1) << shift_);
        for (size_t i = 0; i + 1 < index_.size(); ++i) {
            const uint64_t begin = begin_of(i), next = begin_of(i + 1), end = end_of(i);
            const bool stored = (index_[i] & kStored) != 0;
            if (begin >= first && next >= begin && next < after_all && end > begin && (!stored || end - begin >= bytes_of(i))) continue;
            *error = "block " + std::to_string(i) + " of " + std::to_string(index_.size() - 1) + " does not lie in the file as its index says: it is damaged or cut off";
            return false;
        }
        return true;
    }

protected:
    bool get(uint64_t offset, uint8_t* out, size_t bytes) override {
        while (bytes) {
            const uint64_t number = offset / block_bytes_;
            const size_t at = size_t(offset % block_bytes_), part = std::min(bytes, size_t(block_bytes_) - at);
            const uint8_t* block = load(number);
            if (!block) return false;
            std::memcpy(out, block + at, part);
            offset += part;
            out += part;
            bytes -= part;
        }
        return true;
    }

private:
    struct Block { uint64_t number = ~uint64_t(0); uint64_t used = 0; std::vector<uint8_t> bytes; };

    uint64_t begin_of(size_t i) const { return uint64_t(index_[i] & ~kStored) << shift_; }
    // The last block goes to the end of the file: the word for the end has lost the bits that are shifted away, which the last block needs.
    uint64_t end_of(size_t i) const { return i + 2 < index_.size() ? begin_of(i + 1) : file_->size(); }
    uint32_t bytes_of(uint64_t number) const { return uint32_t(std::min<uint64_t>(block_bytes_, size_ - number * block_bytes_)); }

    const uint8_t* load(uint64_t number) {
        ++now_;
        Block* oldest = &blocks_[0];
        for (Block& b : blocks_) {
            if (b.number == number) {
                b.used = now_;
                return b.bytes.data();
            }
            if (b.used < oldest->used) oldest = &b;
        }
        oldest->number = ~uint64_t(0);                             // until it is there
        oldest->bytes.resize(block_bytes_);
        if (!unpack(number, oldest->bytes.data())) {
            nue_log_write(NUE_LOG_ERROR, "disc", nullptr, 0, "block %llu of the compressed image is damaged", static_cast<unsigned long long>(number));
            return nullptr;
        }
        oldest->number = number;
        oldest->used = now_;
        return oldest->bytes.data();
    }

    bool unpack(uint64_t number, uint8_t* out) {
        const uint64_t begin = begin_of(size_t(number)), end = end_of(size_t(number));
        const uint32_t wanted = bytes_of(number);
        if ((index_[size_t(number)] & kStored) != 0) return file_->read(begin, out, wanted);
        // What is not compressible grows by a few bytes, and a shifted offset leaves room behind the data. More than that is not looked at.
        const uint64_t most = uint64_t(block_bytes_) + block_bytes_ / 8 + 1024 + (uint64_t(1) << shift_);
        packed_.resize(size_t(std::min(end - begin, most)));
        if (!file_->read(begin, packed_.data(), packed_.size()) || inflateReset(&stream_) != Z_OK) return false;
        stream_.next_in = packed_.data();
        stream_.avail_in = uInt(packed_.size());
        stream_.next_out = out;
        stream_.avail_out = block_bytes_;
        return inflate(&stream_, Z_FINISH) == Z_STREAM_END && block_bytes_ - stream_.avail_out >= wanted;
    }

    std::unique_ptr<Source> file_;
    uint64_t size_;
    uint32_t block_bytes_;
    uint8_t shift_;
    std::vector<uint32_t> index_;
    std::vector<Block> blocks_;
    uint64_t now_ = 0;
    std::vector<uint8_t> packed_;
    z_stream stream_{};
    bool ready_ = false;
};

}  // namespace

bool is_cso(Source& file) {
    char magic[4];
    return file.size() >= 4 && file.read(0, magic, sizeof magic) && std::memcmp(magic, "CISO", 4) == 0;
}

std::unique_ptr<Source> open_cso(std::unique_ptr<Source> file, uint32_t cached_blocks, std::string* error) {
    const auto fail = [&](const std::string& text) { *error = text; return nullptr; };
    uint8_t header[kHeaderBytes];
    if (file->size() < sizeof header || !file->read(0, header, sizeof header)) return fail("the header of the compressed image is cut off");
    const uint64_t size = little64(header + 8);
    const uint32_t block_bytes = little32(header + 16);
    const uint8_t version = header[20], shift = header[21];
    if (version > 1) return fail("a compressed image of version " + std::to_string(version) + ", which may use LZ4: only versions 0 and 1 are read");
    if (block_bytes < kDataBytes || block_bytes > kMostBlock || (block_bytes & (block_bytes - 1)) != 0) return fail("the compressed image has blocks of " + std::to_string(block_bytes) + " bytes, which none has");
    if (size == 0 || shift > 31) return fail("the header of the compressed image is damaged");
    const uint64_t blocks = (size - 1) / block_bytes + 1;
    if (blocks > (file->size() - kHeaderBytes) / 4 || (blocks + 1) * 4 > file->size() - kHeaderBytes) return fail("the index of the compressed image is cut off");
    std::vector<uint8_t> words(size_t((blocks + 1) * 4));
    if (!file->read(kHeaderBytes, words.data(), words.size())) return fail("the index of the compressed image cannot be read");
    std::vector<uint32_t> index(size_t(blocks) + 1);
    for (size_t i = 0; i < index.size(); ++i) index[i] = little32(words.data() + i * 4);
    auto source = std::make_unique<CsoSource>(std::move(file), size, block_bytes, shift, std::move(index), cached_blocks);
    if (!source->check(error)) return nullptr;
    if (!source->start()) return fail("there is no memory to unpack it");
    return source;
}

}  // namespace nue::legacy::disc
