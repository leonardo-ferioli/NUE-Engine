#include "black/canvas.hpp"

namespace nue::legacy::host_video {

void Canvas::show(const Held& picture, const Out& out) {
    if (!out) return;
    const StreamInfo& info = picture.info;
    Picture p;
    p.width = info.width;
    p.height = info.height;
    p.crop_left = info.crop_left;
    p.crop_top = info.crop_top;
    p.crop_width = info.crop_width;
    p.crop_height = info.crop_height;
    p.y_pitch = info.width;
    p.uv_pitch = info.width / 2;
    const size_t luma = size_t(p.y_pitch) * info.height, chroma = size_t(p.uv_pitch) * (info.height / 2);
    if (luma_.size() < luma) luma_.resize(luma, 16);
    if (chroma_.size() < chroma) chroma_.resize(chroma, 128);
    p.y = std::span<const uint8_t>(luma_).first(luma);
    p.u = p.v = std::span<const uint8_t>(chroma_).first(chroma);
    p.time = picture.time;
    p.user = picture.user;
    p.type = picture.type == UnitType::B ? 2 : picture.type == UnitType::P ? 1 : 0;
    out(p);
}

}  // namespace nue::legacy::host_video
