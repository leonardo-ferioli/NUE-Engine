#include "bgfx/completion.hpp"
#include "device/store.hpp"

namespace nue::d3d11x {

Completion::~Completion() {
    { std::lock_guard lock(mutex_); stop_ = true; }
    changed_.notify_all();
    if (thread_.joinable()) thread_.join();
}
void Completion::add(::bgfx::nue::d3d::Serial after, void* where, uint64_t value, uint32_t bytes) {
    std::lock_guard lock(mutex_);
    items_.push_back({after, where, value, bytes});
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
        store_release(i.where, i.value, i.bytes);
    }
}

}  // namespace nue::d3d11x
