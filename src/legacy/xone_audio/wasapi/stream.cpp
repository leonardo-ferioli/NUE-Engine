#include "wasapi/stream.hpp"

#include <algorithm>

namespace nue::legacy::xone::audio {

Stream::Stream(const Samples& s, uint32_t frames, bool event) : samples(s), capacity(frames), with_event(event), ring_(size_t(frames) * s.channels), staging_(size_t(frames) * s.frame_bytes) {
    for (auto& v : channel_volume) v = 1.0f;
    output_ = open_output({s.channels, s.rate}, [](void* self, float* out, uint32_t n) { static_cast<Stream*>(self)->pull(out, n); }, this);
}
Stream::~Stream() {
    output_.reset();
    ending_ = true;
    periods_.fetch_add(1);
    periods_.notify_one();
    if (events_) nue_thread_join(events_, nullptr);
}

// The title's event is set by a thread of this module: the kernel's lock is not for the device's.
void Stream::run_events() {
    for (uint32_t seen = 0;;) {
        periods_.wait(seen, std::memory_order_acquire);
        seen = periods_.load(std::memory_order_acquire);
        if (ending_) return;
        kernel::set_event(*event_);
    }
}

void Stream::pull(float* out, uint32_t frames) {
    const uint32_t channels = samples.channels;
    uint32_t n = 0;
    if (taking_.try_lock()) {
        const uint64_t taken = taken_.load(std::memory_order_relaxed);
        n = uint32_t(std::min<uint64_t>(written_.load(std::memory_order_acquire) - taken, frames));
        const uint32_t at = uint32_t(taken % capacity), first = std::min(n, capacity - at);
        std::memcpy(out, &ring_[size_t(at) * channels], size_t(first) * channels * 4);
        std::memcpy(out + size_t(first) * channels, ring_.data(), size_t(n - first) * channels * 4);
        block_start_.store(taken, std::memory_order_relaxed);
        block_time_.store(nue_time_ns(), std::memory_order_relaxed);
        taken_.store(taken + n, std::memory_order_release);
        taking_.unlock();
    }
    std::memset(out + size_t(n) * channels, 0, size_t(frames - n) * channels * 4);
    const float all = mute.load(std::memory_order_relaxed) ? 0.0f : volume.load(std::memory_order_relaxed);
    float gain[8];
    bool plain = true;
    for (uint32_t c = 0; c < channels; ++c) { gain[c] = all * channel_volume[c].load(std::memory_order_relaxed); plain &= gain[c] == 1.0f; }
    if (!plain) for (uint32_t i = 0; i < n * channels; ++i) out[i] *= gain[i % channels];
    if (with_event) { periods_.fetch_add(1, std::memory_order_release); periods_.notify_one(); }
}

HResult Stream::set_event(uint64_t handle) {
    std::lock_guard lock(mutex_);
    if (!with_event) return kEventNotExpected;
    if (!handle) return E_InvalidArg;
    if (event_) return E_Unexpected;
    event_ = kernel::find<kernel::Event>(handle, kernel::Kind::Event);
    return event_ ? S_Ok : hresult_from_win32(kernel::last_error());
}
HResult Stream::start() {
    std::lock_guard lock(mutex_);
    if (started_) return kNotStopped;
    if (with_event && !event_) return kEventNotSet;
    if (with_event && !events_) {
        nue_thread_desc d{};
        d.struct_size = sizeof d;
        d.name = "guest audio";
        d.priority = NUE_THREAD_PRIORITY_HIGH;
        if (nue_thread_create(&d, [](void* self) { static_cast<Stream*>(self)->run_events(); return 0; }, this, &events_) < 0) return E_OutOfMemory;
    }
    started_ = output_->start();
    return started_ ? S_Ok : E_Fail;
}
HResult Stream::stop() {
    std::lock_guard lock(mutex_);
    if (!started_) return S_False;
    output_->stop();
    started_ = false;
    return S_Ok;
}
HResult Stream::reset() {
    std::lock_guard lock(mutex_);
    if (started_) return kNotStopped;
    if (lent_) return int32_t(0x8889000B);                  // AUDCLNT_E_BUFFER_OPERATION_PENDING
    std::lock_guard taking(taking_);
    written_ = taken_ = block_start_ = 0;
    told_ = 0;
    return S_Ok;
}
uint32_t Stream::padding() const { const uint64_t taken = taken_.load(std::memory_order_acquire); return uint32_t(written_.load(std::memory_order_acquire) - taken); }

HResult Stream::get_buffer(uint32_t frames, void** out) {
    if (!out) return E_Pointer;
    std::lock_guard lock(mutex_);
    *out = nullptr;
    if (lent_) return kOutOfOrder;
    if (frames > capacity - padding()) return kBufferTooLarge;
    if (!frames) return S_Ok;
    lent_ = frames;
    *out = staging_.data();
    return S_Ok;
}
HResult Stream::release_buffer(uint32_t frames, uint32_t flags) {
    std::lock_guard lock(mutex_);
    if (!frames) { lent_ = 0; return S_Ok; }
    if (!lent_) return kOutOfOrder;
    if (frames > lent_) return kInvalidSize;
    lent_ = 0;
    const uint64_t written = written_.load(std::memory_order_relaxed);
    const uint32_t at = uint32_t(written % capacity), first = std::min(frames, capacity - at);
    float* const start = &ring_[size_t(at) * samples.channels];
    if (flags & 2) {                                        // AUDCLNT_BUFFERFLAGS_SILENT
        std::memset(start, 0, size_t(first) * samples.channels * 4);
        std::memset(ring_.data(), 0, size_t(frames - first) * samples.channels * 4);
    } else {
        to_float(samples, staging_.data(), start, first);
        to_float(samples, staging_.data() + size_t(first) * samples.frame_bytes, ring_.data(), frames - first);
    }
    written_.store(written + frames, std::memory_order_release);
    return S_Ok;
}

// The output takes blocks; in between, the position goes on with the clock.
void Stream::position(uint64_t& frames, uint64_t& when) const {
    std::lock_guard lock(mutex_);
    const uint64_t start = block_start_.load(std::memory_order_relaxed), end = taken_.load(std::memory_order_acquire);
    const int64_t now = nue_time_ns();
    const uint64_t counter = nue_time_counter(), second = nue_time_counter_frequency();
    when = counter / second * 10000000 + counter % second * 10000000 / second;
    const uint64_t heard = started_ ? std::min<uint64_t>(end, start + uint64_t(std::max<int64_t>(now - block_time_.load(std::memory_order_relaxed), 0)) * samples.rate / 1000000000ull) : end;
    frames = told_ = std::max(told_, heard);                // never back, although the three numbers above are not read at once
}
int64_t Stream::latency() const { return output_->latency(); }

}  // namespace nue::legacy::xone::audio
