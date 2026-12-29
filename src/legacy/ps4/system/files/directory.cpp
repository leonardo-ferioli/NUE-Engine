// Directories: what getdents, getdirentries and read give of one. The records are laid out as the console's file systems do, because titles walk them with
// arithmetic of their own:
//
//   the disk (/data, /temp0, /download0 ...)   records are multiples of 4 bytes, none crosses a multiple of 512, and the last one before it reaches up to it
//   a package (/app0, /addcont0 ...)           records are multiples of 8 bytes; after the last one the position is the directory's size, a multiple of 65536
#include "files/file.hpp"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

namespace nue::legacy::ps4::system::files {
namespace {

constexpr uint64_t kBlock = 512, kPackageBlock = 65536;

struct Layout { std::vector<uint8_t> bytes; std::vector<uint32_t> starts; };     // where each record starts

void append(Layout& to, const std::string& name, uint32_t inode, uint8_t type, bool package) {
    const uint64_t step = package ? 8 : 4, length = (sizeof(DirectoryRecord) + name.size() + 1 + step - 1) / step * step;
    if (!package && to.bytes.size() % kBlock + length > kBlock) {
        const uint64_t end = (to.bytes.size() / kBlock + 1) * kBlock;    // the record before takes the rest of its block
        const uint16_t longer = uint16_t(end - to.starts.back());
        std::memcpy(to.bytes.data() + to.starts.back() + offsetof(DirectoryRecord, bytes), &longer, sizeof longer);
        to.bytes.resize(size_t(end));
    }
    const DirectoryRecord record{inode, uint16_t(length), type, uint8_t(name.size())};
    const size_t at = to.bytes.size();
    to.starts.push_back(uint32_t(at));
    to.bytes.resize(at + size_t(length));
    std::memcpy(to.bytes.data() + at, &record, sizeof record);
    std::memcpy(to.bytes.data() + at + sizeof record, name.data(), name.size());
}

class Directory final : public File {
public:
    Directory(const Place& place, int32_t flags) : File(flags, place.guest), place_(place), package_(place.mount && place.mount->package) {
        if (place_.mount) ++place_.mount->open;
    }
    ~Directory() override { if (place_.mount) --place_.mount->open; }

    int64_t entries(void* to, uint64_t bytes, int64_t* base) override {
        if (!to) return -kEFAULT;
        if (bytes < kBlock) return -kEINVAL;
        std::lock_guard lock(mutex_);
        const Layout& l = layout();
        if (base) *base = position_;
        const auto begin = std::lower_bound(l.starts.begin(), l.starts.end(), uint64_t(position_), [](uint32_t start, uint64_t at) { return start < at; });
        if (begin == l.starts.end()) { position_ = std::max(position_, size()); return 0; }
        auto end = begin;
        while (end != l.starts.end() && record_end(l, end) - *begin <= bytes) ++end;
        const uint64_t taken = (end == l.starts.end() ? l.bytes.size() : *end) - *begin;
        std::memcpy(to, l.bytes.data() + *begin, size_t(taken));
        position_ = end == l.starts.end() ? size() : int64_t(*end);
        return int64_t(taken);
    }

    // The same bytes, wherever they begin and end. (Of a package the console gives records of another shape here.)
    int64_t read(const Iovec* pieces, int32_t count, int64_t offset) override {
        std::lock_guard lock(mutex_);
        const Layout& l = layout();
        const bool here = offset == kHere;
        if (here) offset = position_;
        int64_t done = 0;
        for (int32_t i = 0; i < count; ++i) {
            const uint64_t at = uint64_t(offset + done), end = uint64_t(size());
            const uint64_t n = at < end ? std::min(pieces[i].bytes, end - at) : 0;
            const uint64_t real = at < l.bytes.size() ? std::min<uint64_t>(n, l.bytes.size() - at) : 0;
            if (real) std::memcpy(pieces[i].base, l.bytes.data() + at, size_t(real));
            if (n > real) std::memset(static_cast<uint8_t*>(pieces[i].base) + real, 0, size_t(n - real));
            done += int64_t(n);
        }
        if (here) position_ += done;
        return done;
    }
    int64_t write(const Iovec*, int32_t, int64_t) override { return -kEISDIR; }

    int64_t seek(int64_t offset, int32_t whence) override {
        std::lock_guard lock(mutex_);
        int64_t from = 0;
        switch (whence) {
        case kFromStart: break;
        case kFromHere: from = position_; break;
        case kFromEnd: layout(); from = size(); break;
        case kNextData: case kNextHole: return -kENOTTY;
        default: return -kEINVAL;
        }
        if (offset > INT64_MAX - from) return -kEOVERFLOW;
        if (from + offset < 0) return -kEINVAL;
        return position_ = from + offset;
    }

    int64_t stat(Stat& out) override {
        Info info;
        info.kind = Kind::Directory;
        if (Info now; !look(place_, now) && now.kind == Kind::Directory) info = now;
        fill(out, place_, info);
        std::lock_guard lock(mutex_);
        layout();
        out.size = size();
        if (!package_) { out.block_size = 0x8000; out.blocks = 8; }
        return 0;
    }
    int64_t sync() override { return 0; }
    bool directory() const override { return true; }

private:
    static uint64_t record_end(const Layout& l, std::vector<uint32_t>::const_iterator start) {
        return start + 1 == l.starts.end() ? l.bytes.size() : *(start + 1);
    }
    int64_t size() const {                                               // under the lock, with a layout
        const uint64_t block = package_ ? kPackageBlock : kBlock;
        return int64_t((layout_.bytes.size() + block - 1) / block * block);
    }
    // The names as they were when the reading began: a title that removes the files of a directory while it walks through it misses none. The start of the
    // directory reads them again.
    const Layout& layout() {
        if (position_ != 0 && read_) return layout_;
        Layout l;
        append(l, ".", inode_of(guest()), kRecordDirectory, package_);
        append(l, "..", inode_of(parent_of(guest())), kRecordDirectory, package_);
        list(place_, [&](const Entry& e) {
            const uint8_t type = e.kind == Kind::Directory ? kRecordDirectory : e.kind == Kind::Device ? kRecordDevice : kRecordFile;
            append(l, e.name, inode_of(child_of(guest(), e.name)), type, package_);
        });
        if (!package_) {                                                 // the last block is filled up as well
            const uint64_t end = (l.bytes.size() + kBlock - 1) / kBlock * kBlock;
            const uint16_t longer = uint16_t(end - l.starts.back());
            std::memcpy(l.bytes.data() + l.starts.back() + offsetof(DirectoryRecord, bytes), &longer, sizeof longer);
            l.bytes.resize(size_t(end));
        }
        layout_ = std::move(l);
        read_ = true;
        return layout_;
    }
    const Place place_;
    const bool package_;
    std::mutex mutex_;
    int64_t position_ = 0;
    bool read_ = false;
    Layout layout_;
};

}  // namespace

Opened open_directory(const Place& place, int32_t flags) {
    return {std::make_shared<Directory>(place, flags & ~kOnlyOpening)};
}

}  // namespace nue::legacy::ps4::system::files
