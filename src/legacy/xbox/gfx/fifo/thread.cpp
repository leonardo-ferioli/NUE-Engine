// Where the FIFO runs: on a thread of its own, or inside the store that gave it something to do.
#include "device/chip.hpp"

#include <chrono>

namespace nue::legacy::xbox::gfx {

Fifo::Fifo(Chip& chip) : chip_(chip), threaded_(chip.config.threaded) {
    if (threaded_) thread_ = std::thread([this] { thread(); });
}

Fifo::~Fifo() { stop(); }

void Fifo::stop() {
    if (!thread_.joinable()) return;
    {
        std::lock_guard<std::mutex> lock(m_);
        over_ = true;
        attention_.store(true, std::memory_order_release);
    }
    wake_.notify_all();
    thread_.join();
}

void Fifo::kick() {
    if (!threaded_) return inline_run();
    {
        std::lock_guard<std::mutex> lock(m_);
        ++kicks_;
        busy_.store(true, std::memory_order_release);               // from here on, not only from when the thread has noticed
        attention_.store(true, std::memory_order_release);
    }
    wake_.notify_one();
}

void Fifo::call(const std::function<void()>& f) {
    if (!threaded_) {
        f();
        return inline_run();
    }
    bool done = false;
    std::unique_lock<std::mutex> lock(m_);
    requests_.push_back([&] {
        f();
        std::lock_guard<std::mutex> inner(m_);
        done = true;
        done_.notify_all();
    });
    attention_.store(true, std::memory_order_release);
    wake_.notify_one();
    done_.wait(lock, [&] { return done; });
}

void Fifo::post(std::function<void()> f) {
    if (!threaded_) return f();
    {
        std::lock_guard<std::mutex> lock(m_);
        requests_.push_back(std::move(f));
        attention_.store(true, std::memory_order_release);
    }
    wake_.notify_one();
}

void Fifo::finish() {
    if (!threaded_) return;
    std::unique_lock<std::mutex> lock(m_);
    done_.wait(lock, [&] { return idle_ && requests_.empty() && seen_ == kicks_; });
}

// Without a thread. A store that comes out of a method (the renderer never makes one, a host's interrupt line might) finds the pusher at work, which will see it.
void Fifo::inline_run() {
    if (running_) { attention_.store(true, std::memory_order_release); return; }
    running_ = true;
    do {
        attention_.store(false, std::memory_order_relaxed);
        run();
    } while (attention_.load(std::memory_order_acquire));
    running_ = false;
}

// Runs what was asked for, in order. Called with the lock held and returns with it.
void Fifo::serve(std::unique_lock<std::mutex>& lock) {
    seen_ = kicks_;
    while (!requests_.empty()) {
        std::vector<std::function<void()>> now;
        now.swap(requests_);
        lock.unlock();
        for (const auto& f : now) f();
        lock.lock();
        seen_ = kicks_;
    }
    attention_.store(over_, std::memory_order_release);
}

void Fifo::thread() {
    std::unique_lock<std::mutex> lock(m_);
    for (;;) {
        const auto wanted = [&] { return over_ || !requests_.empty() || seen_ != kicks_; };
        if (parked_) wake_.wait_for(lock, std::chrono::microseconds(200), wanted);      // the game may patch the word any time and tells nobody
        else wake_.wait(lock, wanted);
        if (over_) return;
        idle_ = false;
        busy_.store(true, std::memory_order_release);
        serve(lock);
        if (over_) return;
        lock.unlock();
        run();
        lock.lock();
        if (over_) return;
        if (requests_.empty() && seen_ == kicks_) {
            busy_.store(false, std::memory_order_release);
            idle_ = true;
            done_.notify_all();
        }
    }
}

}  // namespace nue::legacy::xbox::gfx
