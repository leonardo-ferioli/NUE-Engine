// The sound between a title and the output: what IAudioClient, IAudioRenderClient, IAudioClock and the volumes of one stream share.
#pragma once
#include "output/output.hpp"
#include "wasapi/format.hpp"
#include "kernel/kernel.hpp"

#include "nue/core.h"

#include <mutex>
#include <vector>

namespace nue::legacy::xone::audio {

inline constexpr uint32_t kPeriodFrames = 480;              // the console mixes every 10 ms

class Stream {
public:
    Stream(const Samples& samples, uint32_t frames, bool with_event);
    ~Stream();

    const Samples samples;
    const uint32_t capacity;                                // frames
    const bool with_event;

    HResult set_event(uint64_t handle);
    HResult start();
    HResult stop();
    HResult reset();
    uint32_t padding() const;                               // frames written and not yet taken by the output
    HResult get_buffer(uint32_t frames, void** out);
    HResult release_buffer(uint32_t frames, uint32_t flags);
    void position(uint64_t& frames, uint64_t& when) const;  // `when` in units of 100 ns of QueryPerformanceCounter
    int64_t latency() const;

    // Per channel, and the whole.
    std::atomic<float> channel_volume[8];
    std::atomic<float> volume{1.0f};
    std::atomic<bool> mute{false};

private:
    void pull(float* out, uint32_t frames);
    void run_events();

    mutable std::mutex mutex_;                              // the title's calls
    std::mutex taking_;                                     // pull, against reset; the output's thread only tries it
    std::vector<float> ring_;
    std::vector<uint8_t> staging_;
    uint32_t lent_ = 0;                                     // frames of a GetBuffer that waits for its ReleaseBuffer
    bool started_ = false;
    std::atomic<uint64_t> written_{0}, taken_{0};
    std::atomic<uint64_t> block_start_{0};                  // taken_ before the last block, and when it was taken
    std::atomic<int64_t> block_time_{0};
    mutable uint64_t told_ = 0;                             // the last position told
    kernel::Ref<kernel::Event> event_;
    std::atomic<uint32_t> periods_{0};
    std::atomic<bool> ending_{false};
    nue_thread events_ = nullptr;
    std::unique_ptr<Output> output_;                        // goes first: nothing calls pull after it
};

enum : HResult {
    kNotInitialized = int32_t(0x88890001), kAlreadyInitialized = int32_t(0x88890002), kWrongEndpoint = int32_t(0x88890003), kNotStopped = int32_t(0x88890005), kBufferTooLarge = int32_t(0x88890006),
    kOutOfOrder = int32_t(0x88890007), kUnsupportedFormat = int32_t(0x88890008), kInvalidSize = int32_t(0x88890009), kExclusiveNotAllowed = int32_t(0x8889000E), kEventNotExpected = int32_t(0x88890011),
    kEventNotSet = int32_t(0x88890014), kInvalidStreamFlag = int32_t(0x88890021)
};

}  // namespace nue::legacy::xone::audio
