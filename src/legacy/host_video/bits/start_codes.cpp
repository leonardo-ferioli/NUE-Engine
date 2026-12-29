#include "bits/start_codes.hpp"

namespace nue::legacy::host_video {
namespace {
size_t find_prefix(std::span<const uint8_t> s, size_t from) {
    size_t i = from;
    while (i + 3 <= s.size()) {
        const uint8_t third = s[i + 2];
        if (third == 0) ++i;                            // it may be the first or second byte of one
        else if (third == 1 && s[i] == 0 && s[i + 1] == 0) return i;
        else i += 3;                                    // no start code goes over a byte that is neither
    }
    return s.size();
}
}  // namespace

StartCodes::StartCodes(std::span<const uint8_t> stream) : stream_(stream), at_(find_prefix(stream, 0)) {}

bool StartCodes::next(Section& out) {
    if (stream_.size() - at_ < 4) return false;         // none, or one without its code
    const size_t end = find_prefix(stream_, at_ + 4);
    out.code = stream_[at_ + 3];
    out.body = stream_.subspan(at_ + 4, end - at_ - 4);
    out.onwards = stream_.subspan(at_);
    at_ = end;
    return true;
}

}  // namespace nue::legacy::host_video
