// What a descriptor leads to. One of these is made by open(); dup() lets a second number lead to the same one, with the same position. Everything in it may
// be called from several threads at once. The functions answer a count, a position or 0, or minus an errno; the functions a title calls make a kernel error
// or -1 and errno out of that.
#pragma once
#include "files/paths.hpp"
#include "files/types.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace nue::legacy::ps4::system::files {

inline constexpr int64_t kHere = -1;                                     // at the position, which moves

class File {
public:
    File(int32_t flags, std::string guest) : flags_(flags), guest_(std::move(guest)) {}
    virtual ~File();                                                     // locks.cpp: what flock gave it ends with it
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    // `count` is at least 1, every buffer is there, and the file was opened for it.
    virtual int64_t read(const Iovec* pieces, int32_t count, int64_t offset) = 0;
    virtual int64_t write(const Iovec* pieces, int32_t count, int64_t offset) = 0;
    virtual int64_t seek(int64_t, int32_t) { return -kESPIPE; }
    virtual int64_t stat(Stat& out) = 0;
    virtual int64_t truncate(int64_t) { return -kEINVAL; }
    virtual int64_t sync() { return -kEINVAL; }
    virtual int64_t entries(void*, uint64_t, int64_t*) { return -kENOTDIR; }                  // getdirentries
    virtual int64_t ready(int32_t wanted, int64_t) { return wanted & (kPollIn | kPollOut); }  // Descriptor::poll. Files and devices never let anybody wait
    virtual int64_t left() { return 0; }                                 // how many bytes there are from the position to the end, for who asks before reading
    virtual int64_t request(uint32_t, void*) { return -kENOTTY; }                             // ioctl
    virtual int64_t set_flags(int32_t flags) { flags_.store(flags); return 0; }
    virtual int32_t flags() const { return flags_.load(); }              // of open, without those that only opening knows
    virtual bool terminal() const { return false; }
    virtual bool directory() const { return false; }
    virtual const Descriptor* foreign() const { return nullptr; }        // it belongs to another part of the console

    bool readable() const { return (flags_.load() & kAccessMask) != kWriteOnly; }
    bool writable() const { return (flags_.load() & kAccessMask) != kReadOnly; }
    const std::string& guest() const { return guest_; }                  // the path it was opened with; empty: it has none
    std::atomic<bool> locked{false};                                     // it has, or had, something of flock

private:
    std::atomic<int32_t> flags_;
    const std::string guest_;
};
using FileRef = std::shared_ptr<File>;

struct Opened { FileRef file; int32_t error = 0; };
Opened open_regular(const Place& place, const Info& info, int32_t flags);                     // regular.cpp. `info`: what was there before
Opened open_directory(const Place& place, int32_t flags);                                     // directory.cpp
FileRef open_foreign(const Descriptor& descriptor);                                           // foreign.cpp

int64_t bytes_of(const Iovec* pieces, int32_t count);                    // minus kEINVAL: more than there can be. Minus kEFAULT: a buffer that is null

}  // namespace nue::legacy::ps4::system::files
