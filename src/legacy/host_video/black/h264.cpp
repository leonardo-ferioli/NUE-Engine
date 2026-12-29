#include "black/makers.hpp"

#include "black/canvas.hpp"
#include "black/show_order.hpp"
#include "h264/picture_order.hpp"

#include <algorithm>

namespace nue::legacy::host_video {
namespace {
struct Found {                                          // in one unit
    bool anything = false, damaged = false;
    std::optional<h264::Slice> slice;                   // the first one of the picture
    std::optional<h264::Slice> other_field;             // the first one of the second field, when both are in the unit
};

class BlackH264 final : public Decoder {
public:
    bool decode(std::span<const uint8_t> unit, int64_t time, uint64_t user, const Out& out) override {
        const Found found = read(unit);
        if (!found.anything) return false;
        if (!found.slice) return !found.damaged;        // parameter sets alone, or messages
        const h264::Slice& slice = *found.slice;
        const std::shared_ptr<const h264::Sps> sps = slice.known ? slice.sps : sets_.newest;
        if (!sps) return false;                         // no size yet

        std::optional<int64_t> count;
        if (slice.known) count = order_.next(slice);
        if (field_ && second_field(slice)) {
            field_->count = field_->count && count ? std::optional(std::min(*field_->count, *count)) : std::nullopt;
            close_field(out);
            return !found.damaged;
        }
        close_field(out);                               // its other half did not come
        if (slice.idr || slice.forgets) flush(out);     // whatever came before is shown before

        Held picture{sps->info, time, user, slice.type, count};
        if (found.other_field) {
            const std::optional<int64_t> other = order_.next(*found.other_field);
            picture.count = count && other ? std::optional(std::min(*count, *other)) : std::nullopt;
        } else if (slice.known && slice.field) {
            field_ = picture;
            field_bottom_ = slice.bottom;
            field_number_ = slice.frame_number;
            return !found.damaged;
        }
        give(picture, out);
        return !found.damaged;
    }

    void flush(const Out& out) override {
        close_field(out);
        while (waiting_.size() != 0) canvas_.show(waiting_.take(), out);
    }

    void reset() override {                             // the parameter sets stay: a film that goes on somewhere else does not always bring them again
        waiting_.clear();
        field_.reset();
        order_.reset();
    }

private:
    Found read(std::span<const uint8_t> unit) {
        Found found;
        StartCodes codes(unit);
        Section section;
        h264::Nal nal;
        while (codes.next(section)) {
            found.anything = true;
            bool good = h264::as_nal(section, nal);
            if (good && nal.type == h264::SequenceSet) good = sets_.add_sps(nal.body);
            else if (good && nal.type == h264::PictureSet) good = sets_.add_pps(nal.body);
            else if (good && nal.slice()) {
                h264::Slice slice;
                good = h264::read_slice(nal, sets_, slice);
                if (good && !slice.spare) add(found, slice);
            }
            if (!good) found.damaged = true;
        }
        return found;
    }

    static void add(Found& found, const h264::Slice& slice) {
        if (!found.slice) found.slice = slice;
        else if (!found.other_field && slice.known && found.slice->known && slice.field && found.slice->field && slice.bottom != found.slice->bottom) found.other_field = slice;
    }

    // Two fields of opposite kinds with one number make one frame, also when each comes in a unit of its own (3.30, 7.4.1.2.4).
    bool second_field(const h264::Slice& slice) const {
        return slice.known && slice.field && slice.bottom != field_bottom_ && slice.frame_number == field_number_ && !slice.idr && !slice.forgets;
    }

    void close_field(const Out& out) {
        if (!field_) return;
        const Held picture = *field_;
        field_.reset();
        give(picture, out);
    }

    void give(const Held& picture, const Out& out) {
        waiting_.add(picture);
        while (waiting_.size() > picture.info.reorder_frames) canvas_.show(waiting_.take(), out);
    }

    h264::Sets sets_;
    h264::PictureOrder order_;
    ShowOrder waiting_;
    std::optional<Held> field_;                         // a frame of which one field has come
    bool field_bottom_ = false;
    uint32_t field_number_ = 0;
    Canvas canvas_;
};
}  // namespace

std::unique_ptr<Decoder> black_h264() { return std::make_unique<BlackH264>(); }

}  // namespace nue::legacy::host_video
