#include "layout.hpp"

namespace nue::legacy::chd {

// As MAME counts them (cdrom_file's constructor for an image): a pregap that the image has moves the beginning of its own track, one that it does not have and a postgap move everything after them.
bool lay_out(const std::vector<TrackInfo>& tracks, std::vector<Stretch>* out) {
    out->clear();
    uint64_t at = 0;
    for (const TrackInfo& t : tracks) {
        uint32_t missing = t.pregap_in_image ? 0 : t.pregap;
        // Every disc begins with two seconds before sector 0. A first track that has a pregap of two seconds which is not in the image means these.
        if (out->empty() && missing == disc::kLeadIn) missing = 0;
        const uint64_t kept = at + missing, kept_end = kept + t.frames, end = kept_end + t.postgap;
        if (end > 0xFFFFFFFF - disc::kLeadIn) return false;
        Stretch s;
        s.begin = uint32_t(at);
        s.kept = uint32_t(kept);
        s.kept_end = uint32_t(kept_end);
        s.first = uint32_t(kept + (t.pregap_in_image ? t.pregap : 0));
        s.end = uint32_t(end);
        s.image_frame = t.image_frame;
        out->push_back(s);
        at = end;
    }
    return true;
}

}  // namespace nue::legacy::chd
