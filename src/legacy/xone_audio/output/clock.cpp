// No device: a thread asks for the sound at the right pace, so a title that follows it keeps running.
#include "output/output.hpp"

#include "nue/core.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace nue::legacy::xone::audio {
namespace {
class ClockOutput final : public Output {
public:
    ClockOutput(OutputFormat f, Pull pull, void* user) : frames_(f.rate / 100), block_(size_t(frames_) * f.channels), pull_(pull), user_(user), thread_([this] { run(); }) {}
    ~ClockOutput() override { { std::lock_guard lock(mutex_); ending_ = true; } change_.notify_all(); thread_.join(); }
    bool start() override { { std::lock_guard lock(mutex_); running_ = true; } change_.notify_all(); return true; }
    void stop() override { std::lock_guard lock(mutex_); running_ = false; }
    int64_t latency() const override { return 100000; }
private:
    void run() {
        nue_thread_set_current_name("silent output");
        std::unique_lock lock(mutex_);
        auto next = std::chrono::steady_clock::now();
        for (;;) {
            if (!running_) { change_.wait(lock, [&] { return running_ || ending_; }); next = std::chrono::steady_clock::now(); }
            if (ending_) return;
            lock.unlock();
            pull_(user_, block_.data(), frames_);
            lock.lock();
            next += std::chrono::milliseconds(10);
            const auto now = std::chrono::steady_clock::now();
            if (now - next > std::chrono::milliseconds(200)) next = now;       // the machine was asleep
            change_.wait_until(lock, next, [&] { return ending_; });
        }
    }
    const uint32_t frames_;
    std::vector<float> block_;
    const Pull pull_;
    void* const user_;
    std::mutex mutex_;
    std::condition_variable change_;
    bool running_ = false, ending_ = false;
    std::thread thread_;                                    // last: it uses the rest
};
}  // namespace

std::unique_ptr<Output> open_clock(OutputFormat format, Output::Pull pull, void* user) { return std::make_unique<ClockOutput>(format, pull, user); }

}  // namespace nue::legacy::xone::audio
