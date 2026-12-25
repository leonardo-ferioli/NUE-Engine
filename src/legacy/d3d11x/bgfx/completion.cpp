#include "bgfx/completion.hpp"
#include <atomic>

namespace nue::d3d11x {

Completion::~Completion() {
    { std::lock_guard lock(mutex_); stop_ = true; }
    changed_.notify_all();
    if (thread_.joinable()) thread_.join();
}
void Completion::add(::bgfx::nue::d3d::Serial after, uint64_t* where, uint64_t value) {
    std::lock_guard lock(mutex_);
    items_.push_back({after, where, value});
    if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
    changed_.notify_all();
}
void Completion::run() {
    for (;;) {
        Item i;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [&] { return stop_ || !items_.empty(); });
            if (items_.empty()) return;
            i = items_.front();
            items_.pop_front();
        }
        ::bgfx::nue::d3d::wait(i.after);
#if defined(__clang__) || defined(__GNUC__)
        __atomic_store_n(i.where, i.value, __ATOMIC_RELEASE);   // the NDK's library has no std::atomic_ref
#else
        std::atomic_ref<uint64_t>(*i.where).store(i.value, std::memory_order_release);
#endif
    }
}

}  // namespace nue::d3d11x
