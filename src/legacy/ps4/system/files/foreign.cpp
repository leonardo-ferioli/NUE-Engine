// Descriptors of what is not a file (Services::add_descriptor): sockets. The part of the console that has them handed over five functions; here they stand
// behind a number like any other. Its close() is called once, when no number leads there any more and no call that has begun is still inside it.
#include "files/descriptors.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <vector>

namespace nue::legacy::ps4::system::files {
namespace {

class Foreign final : public File {
public:
    explicit Foreign(const Descriptor& descriptor) : File(kReadWrite, {}), descriptor_(descriptor) {}
    ~Foreign() override { if (close_it_ && descriptor_.close) descriptor_.close(descriptor_.object); }

    // Several buffers are one read and one write: a datagram is not taken apart, and what fills the first ones does not wait for the rest.
    int64_t read(const Iovec* pieces, int32_t count, int64_t offset) override {
        if (offset != kHere) return -kESPIPE;
        if (!descriptor_.read) return -kEOPNOTSUPP;
        if (count == 1) return descriptor_.read(descriptor_.object, pieces->base, pieces->bytes);
        std::vector<uint8_t> all(room_for(pieces, count));
        const int64_t got = descriptor_.read(descriptor_.object, all.data(), all.size());
        uint64_t done = 0;
        for (int32_t i = 0; got > 0 && i < count && done < uint64_t(got); ++i) {
            const uint64_t n = std::min(pieces[i].bytes, uint64_t(got) - done);
            if (n) std::memcpy(pieces[i].base, all.data() + done, size_t(n));
            done += n;
        }
        return got;
    }
    int64_t write(const Iovec* pieces, int32_t count, int64_t offset) override {
        if (offset != kHere) return -kESPIPE;
        if (!descriptor_.write) return -kEOPNOTSUPP;
        if (count == 1) return descriptor_.write(descriptor_.object, pieces->base, pieces->bytes);
        std::vector<uint8_t> all(room_for(pieces, count));
        size_t done = 0;
        for (int32_t i = 0; i < count && done < all.size(); ++i) {
            const size_t n = std::min(size_t(pieces[i].bytes), all.size() - done);
            if (n) std::memcpy(all.data() + done, pieces[i].base, n);
            done += n;
        }
        return descriptor_.write(descriptor_.object, all.data(), done);
    }
    int64_t stat(Stat& out) override {
        out = Stat{};
        out.mode = uint16_t(kSocketKind | 0666);
        out.links = 1;
        return 0;
    }
    int64_t ready(int32_t wanted, int64_t timeout_us) override {
        return descriptor_.poll ? descriptor_.poll(descriptor_.object, wanted, timeout_us) : wanted & (kPollIn | kPollOut);
    }
    int64_t request(uint32_t request, void* argument) override {
        if (request != kSetNonBlock) return -kENOTTY;
        const int32_t now = flags();
        return now < 0 ? now : set_flags(*static_cast<const int32_t*>(argument) ? now | kNonBlock : now & ~kNonBlock);
    }
    int32_t flags() const override { return descriptor_.control ? descriptor_.control(descriptor_.object, kGetFlags, 0) : File::flags(); }
    int64_t set_flags(int32_t flags) override {
        return descriptor_.control ? descriptor_.control(descriptor_.object, kSetFlags, flags) : File::set_flags(flags);
    }
    const Descriptor* foreign() const override { return &descriptor_; }
    void leave_open() { close_it_ = false; }

private:
    static size_t room_for(const Iovec* pieces, int32_t count) {         // no socket moves more than this at once
        return size_t(std::min<int64_t>(bytes_of(pieces, count), 16 << 20));
    }
    const Descriptor descriptor_;
    std::atomic<bool> close_it_{true};
};

}  // namespace

FileRef open_foreign(const Descriptor& descriptor) { return std::make_shared<Foreign>(descriptor); }

int32_t add_descriptor(const Descriptor& descriptor) {
    FileRef file = open_foreign(descriptor);
    const FileRef mine = file;                                           // so that a table without room does not close what the caller still has
    const int32_t number = descriptors().add(std::move(file));
    if (number < 0) static_cast<Foreign&>(*mine).leave_open();
    return number;
}

bool find_descriptor(int32_t number, Descriptor& out) {
    const FileRef file = descriptors().get(number);
    const Descriptor* const descriptor = file ? file->foreign() : nullptr;
    if (descriptor) out = *descriptor;
    return descriptor != nullptr;
}

void remove_descriptor(int32_t number) {
    const FileRef file = descriptors().get(number);
    if (!file || !file->foreign()) return;
    bool last = false;
    const FileRef gone = descriptors().forget(number, last);
    if (last && gone->foreign()) static_cast<Foreign&>(*gone).leave_open();
}

}  // namespace nue::legacy::ps4::system::files
