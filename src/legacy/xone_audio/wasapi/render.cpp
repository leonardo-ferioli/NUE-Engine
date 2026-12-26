// IAudioRenderClient and IAudioClock: the frames going in, and how far they are.
#include "wasapi/services.hpp"

namespace nue::legacy::xone::audio {
namespace {
struct IAudioRenderClient; struct IAudioClock;

class RenderClient final : public Object<RenderClient, Interface<IAudioRenderClient>> {
public:
    static constexpr Guid kIids[] = {{0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}}};
    explicit RenderClient(std::shared_ptr<Stream> s) : stream_(std::move(s)) {
        vtable = vtable_named<Interface<IAudioRenderClient>, NUE_XONE_IUNKNOWN(RenderClient), &RenderClient::GetBuffer, &RenderClient::ReleaseBuffer>("IAudioRenderClient");
    }
    HResult GetBuffer(uint32_t frames, void** out) { return stream_->get_buffer(frames, out); }
    HResult ReleaseBuffer(uint32_t frames, uint32_t flags) { return stream_->release_buffer(frames, flags); }
private:
    const std::shared_ptr<Stream> stream_;
};

class Clock final : public Object<Clock, Interface<IAudioClock>> {
public:
    static constexpr Guid kIids[] = {{0xCD63314F, 0x3FBA, 0x4A1B, {0x81, 0x2C, 0xEF, 0x96, 0x35, 0x87, 0x28, 0xE7}}};
    explicit Clock(std::shared_ptr<Stream> s) : stream_(std::move(s)) {
        vtable = vtable_named<Interface<IAudioClock>, NUE_XONE_IUNKNOWN(Clock), &Clock::GetFrequency, &Clock::GetPosition, &Clock::GetCharacteristics>("IAudioClock");
    }
    HResult GetFrequency(uint64_t* out) { if (!out) return E_Pointer; *out = uint64_t(stream_->samples.rate) * stream_->samples.frame_bytes; return S_Ok; }       // it counts bytes
    HResult GetPosition(uint64_t* out, uint64_t* when) {
        if (!out) return E_Pointer;
        uint64_t frames, now;
        stream_->position(frames, now);
        *out = frames * stream_->samples.frame_bytes;
        if (when) *when = now;
        return S_Ok;
    }
    HResult GetCharacteristics(uint32_t* out) { if (!out) return E_Pointer; *out = 1; return S_Ok; }
private:
    const std::shared_ptr<Stream> stream_;
};
}  // namespace

void* make_render_client(const Guid& iid, const std::shared_ptr<Stream>& s) { return iid == RenderClient::kIids[0] ? make<RenderClient>(s)->guest() : nullptr; }
void* make_clock(const Guid& iid, const std::shared_ptr<Stream>& s) { return iid == Clock::kIids[0] ? make<Clock>(s)->guest() : nullptr; }

}  // namespace nue::legacy::xone::audio
