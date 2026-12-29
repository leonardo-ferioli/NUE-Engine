// Files, over nue_file. Positions are kept here: O_APPEND, pread on the same descriptor and two threads reading one after the other all look at them.
#include "files/events.hpp"
#include "files/file.hpp"
#include "files/host.hpp"

#include "nue/core.h"
#include "nue/storage.h"

#include <algorithm>
#include <mutex>

namespace nue::legacy::ps4::system::files {
namespace {

std::mutex& appending() { static auto* m = new std::mutex; return *m; }          // finding the end and writing there are one step

class Regular final : public File {
public:
    Regular(nue_file handle, const Place& place, const Info& info, int32_t flags) : File(flags, place.guest), handle_(handle), place_(place), opened_(info) {
        ++place_.mount->open;
    }
    ~Regular() override { nue_file_close(handle_); --place_.mount->open; }

    int64_t read(const Iovec* pieces, int32_t count, int64_t offset) override {
        std::unique_lock lock(position_mutex_, std::defer_lock);
        if (offset == kHere) { lock.lock(); offset = position_; }
        int64_t done = 0;
        for (int32_t i = 0; i < count; ++i) {
            if (!pieces[i].bytes) continue;
            size_t got = 0;
            const nue_result r = nue_file_read_at(handle_, uint64_t(offset + done), pieces[i].base, size_t(pieces[i].bytes), &got);
            done += int64_t(got);
            if (r < 0 && r != NUE_ERR_END_OF_DATA && !done) return -errno_of(r);
            if (r < 0 || got < pieces[i].bytes) break;
        }
        if (lock.owns_lock()) position_ += done;
        return done;
    }

    int64_t write(const Iovec* pieces, int32_t count, int64_t offset) override {
        if (!watched()) return put(pieces, count, offset);
        uint64_t before = 0, after = 0;
        nue_file_size(handle_, &before);
        const int64_t done = put(pieces, count, offset);
        nue_file_size(handle_, &after);
        if (done > 0) changed(guest(), after > before ? kNoteWrite | kNoteExtend : kNoteWrite);
        return done;
    }

    int64_t seek(int64_t offset, int32_t whence) override {
        std::lock_guard lock(position_mutex_);
        int64_t from = 0;
        switch (whence) {
        case kFromStart: break;
        case kFromHere: from = position_; break;
        case kFromEnd: {
            uint64_t size = 0;
            if (const nue_result r = nue_file_size(handle_, &size); r < 0) return -errno_of(r);
            from = int64_t(size);
            break;
        }
        case kNextData: case kNextHole: return -kENOTTY;                 // the console's file systems do not know them
        default: return -kEINVAL;
        }
        if (offset > INT64_MAX - from) return -kEOVERFLOW;               // `from` is never negative
        if (from + offset < 0) return -kEINVAL;
        return position_ = from + offset;
    }

    int64_t stat(Stat& out) override {
        Info info = opened_;
        Info now;
        if (!look(place_, now) && now.kind == Kind::File) info = now;    // else it was renamed or removed since
        uint64_t size = 0;
        if (nue_file_size(handle_, &size) >= 0) info.size = size;
        fill(out, place_, info);
        return 0;
    }

    int64_t truncate(int64_t size) override {
        if (size < 0) return -kEINVAL;
        uint64_t before = 0;
        nue_file_size(handle_, &before);
        const nue_result r = nue_file_set_size(handle_, uint64_t(size));
        if (r >= 0) { changed(guest(), kNoteAttributes); return 0; }
        return -(uint64_t(size) > before && full(uint64_t(size) - before) ? int32_t(kENOSPC) : errno_of(r));
    }
    int64_t left() override {
        std::lock_guard lock(position_mutex_);
        uint64_t size = 0;
        return nue_file_size(handle_, &size) < 0 ? 0 : std::max<int64_t>(int64_t(size) - position_, 0);
    }
    int64_t sync() override {
        const nue_result r = writable() ? nue_file_sync(handle_) : NUE_OK;
        return r < 0 ? -errno_of(r) : 0;
    }

private:
    int64_t put(const Iovec* pieces, int32_t count, int64_t offset) {
        const int32_t how = flags();
        std::unique_lock lock(position_mutex_, std::defer_lock), end(appending(), std::defer_lock);
        const bool here = offset == kHere;
        if (here) { lock.lock(); offset = position_; }
        if (how & kAppend) {
            end.lock();
            uint64_t size = 0;
            if (const nue_result r = nue_file_size(handle_, &size); r < 0) return -errno_of(r);
            offset = int64_t(size);
        }
        if (bytes_of(pieces, count) > INT64_MAX - offset) return -kEFBIG;
        int64_t done = 0;
        for (int32_t i = 0; i < count; ++i) {
            if (!pieces[i].bytes) continue;
            size_t some = 0;
            const nue_result r = nue_file_write_at(handle_, uint64_t(offset + done), pieces[i].base, size_t(pieces[i].bytes), &some);
            done += int64_t(some);
            if (r < 0 && !done) return -(full(pieces[i].bytes) ? int32_t(kENOSPC) : errno_of(r));
            if (r < 0 || some < pieces[i].bytes) break;
        }
        if (here) position_ = offset + done;
        if (done && (how & (kSync | kDataSync))) nue_file_sync(handle_);
        return done;
    }
    bool full(uint64_t wanted) const { Room now; return room(place_, now) && now.free < wanted; }
    const nue_file handle_;
    const Place place_;
    const Info opened_;
    std::mutex position_mutex_;
    int64_t position_ = 0;
};

}  // namespace

Opened open_regular(const Place& place, const Info& info, int32_t flags) {
    const bool writes = (flags & kAccessMask) != kReadOnly, reads = (flags & kAccessMask) != kWriteOnly;
    nue_file handle = 0;
    nue_result r = NUE_OK;
    if (info.kind == Kind::None && !writes) {                            // made, and then only read: NUE makes files to write in
        r = nue_file_open(place.host.c_str(), NUE_OPEN_WRITE | NUE_OPEN_CREATE | (flags & kExclusive ? NUE_OPEN_EXCLUSIVE : 0u), &handle);
        if (r < 0) return {nullptr, errno_of(r)};
        nue_file_close(handle);
    }
    nue_open_flags how = (reads ? NUE_OPEN_READ : 0u) | (writes ? NUE_OPEN_WRITE : 0u);
    if (writes && (flags & kCreate)) how |= NUE_OPEN_CREATE | (flags & kExclusive ? NUE_OPEN_EXCLUSIVE : 0u);
    if (writes && (flags & kTruncate)) how |= NUE_OPEN_TRUNCATE;
    r = nue_file_open(place.host.c_str(), how, &handle);
    if (r < 0) return {nullptr, errno_of(r)};
    Info at_first = info;
    at_first.kind = Kind::File;
    return {std::make_shared<Regular>(handle, place, at_first, flags & ~kOnlyOpening)};
}

int64_t bytes_of(const Iovec* pieces, int32_t count) {
    int64_t all = 0;
    for (int32_t i = 0; i < count; ++i) {
        if (pieces[i].bytes > uint64_t(INT64_MAX - all)) return -kEINVAL;
        if (pieces[i].bytes && !pieces[i].base) return -kEFAULT;
        all += int64_t(pieces[i].bytes);
    }
    return all;
}

}  // namespace nue::legacy::ps4::system::files
