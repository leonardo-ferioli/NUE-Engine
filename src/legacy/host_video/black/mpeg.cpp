#include "black/makers.hpp"

#include "black/canvas.hpp"
#include "mpeg/unit.hpp"

namespace nue::legacy::host_video {
namespace {
// A B picture is shown at once. The others wait for the next one that is not a B picture: until then, B pictures that lie before them may still come (H.262, 6.1.1.11).
class BlackMpeg final : public Decoder {
public:
    explicit BlackMpeg(Codec codec) : read_(codec == Codec::DivX ? mpeg::read_unit_mpeg4 : mpeg::read_unit_mpeg2) {}

    bool decode(std::span<const uint8_t> unit, int64_t time, uint64_t user, const Out& out) override {
        const mpeg::Unit found = read_(unit);
        if (!found.anything) return false;
        if (found.sized) info_ = found.info;
        if (found.type == UnitType::Unknown) return !found.damaged;
        if (!info_) return false;                       // no size yet

        const bool second = field_ && found.fields != mpeg::WholeFrame && found.fields != fields_ && found.number == number_;
        close_field(out);
        if (second) return !found.damaged;
        const Held picture{*info_, time, user, found.type, std::nullopt};
        if (found.fields == mpeg::WholeFrame) {
            give(picture, out);
        } else {
            field_ = picture;
            fields_ = found.fields;
            number_ = found.number;
        }
        return !found.damaged;
    }

    void flush(const Out& out) override {
        close_field(out);
        show_waiting(out);
    }

    void reset() override {
        field_.reset();
        waiting_.reset();
    }

private:
    void give(const Held& picture, const Out& out) {
        if (picture.type == UnitType::B) return canvas_.show(picture, out);
        show_waiting(out);
        if (picture.info.reorder_frames == 0) return canvas_.show(picture, out);
        waiting_ = picture;
    }

    void show_waiting(const Out& out) {
        if (!waiting_) return;
        const Held picture = *waiting_;
        waiting_.reset();
        canvas_.show(picture, out);
    }

    void close_field(const Out& out) {
        if (!field_) return;
        const Held picture = *field_;
        field_.reset();
        give(picture, out);
    }

    mpeg::Unit (*read_)(std::span<const uint8_t>);
    std::optional<StreamInfo> info_;
    std::optional<Held> waiting_;
    std::optional<Held> field_;                         // a frame of which one field has come
    uint32_t fields_ = 0, number_ = 0;
    Canvas canvas_;
};
}  // namespace

std::unique_ptr<Decoder> black_mpeg(Codec codec) { return std::make_unique<BlackMpeg>(codec); }

}  // namespace nue::legacy::host_video
