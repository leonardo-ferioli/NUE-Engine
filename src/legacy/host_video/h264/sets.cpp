#include "h264/parameter_sets.hpp"

#include "h264/nal.hpp"

namespace nue::legacy::host_video {
namespace h264 {

bool Sets::add_sps(std::span<const uint8_t> body) {
    auto set = std::make_shared<Sps>();
    if (!read_sps(body, *set)) return false;
    newest = std::move(set);
    sps[newest->id] = newest;
    return true;
}

bool Sets::add_pps(std::span<const uint8_t> body) {
    Pps set;
    if (!read_pps(body, set)) return false;
    pps[set.id] = set;
    return true;
}

}  // namespace h264

bool read_h264(std::span<const uint8_t> annex_b, StreamInfo& out) {
    StartCodes codes(annex_b);
    Section section;
    h264::Nal nal;
    while (codes.next(section)) {
        if (!h264::as_nal(section, nal) || nal.type != h264::SequenceSet) continue;
        h264::Sps set;
        if (!h264::read_sps(nal.body, set)) return false;
        out = set.info;
        return true;
    }
    return false;
}

}  // namespace nue::legacy::host_video
