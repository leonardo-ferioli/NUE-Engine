// Work that waits, in a thread that nobody waits for once its result is not wanted any more: the systems have no resolver that can be told to stop.
#pragma once
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

namespace nue::legacy::host_sockets::host {

template <class Result> class Later {                       // belongs to whoever asked and to the thread, whichever goes last
public:
    using Then = std::function<void(const Result&)>;
    // The thread may outlive whoever asked, so `work` holds on to nothing that ends before it. When there is no thread to be had, the result is `otherwise`, at once.
    static std::shared_ptr<Later> start(std::function<Result()> work, Then then, Result otherwise) {
        auto s = std::make_shared<Later>();
        try {
            std::thread([s, work = std::move(work), then] { s->answer(work(), then); }).detach();
        } catch (const std::system_error&) {
            s->answer(std::move(otherwise), then);
        }
        return s;
    }
    // Afterwards `then` does not run and will not: if it runs now, this waits for its end, unless it is `then` itself that lets go.
    void forget() {
        std::unique_lock lock(mutex_);
        forgotten_ = true;
        if (teller_ != std::this_thread::get_id()) changed_.wait(lock, [&] { return !telling_; });
    }
    bool done() const { std::lock_guard lock(mutex_); return done_; }
    const Result& result() const { return result_; }        // written once, before done()
    bool wait(uint32_t milliseconds) {
        std::unique_lock lock(mutex_);
        return changed_.wait_for(lock, std::chrono::milliseconds(milliseconds), [&] { return done_; });
    }
private:
    void answer(Result r, const Then& then) {
        {
            std::lock_guard lock(mutex_);
            if (forgotten_) return;
            result_ = std::move(r);
            done_ = true;
            telling_ = bool(then);
            teller_ = std::this_thread::get_id();
        }
        changed_.notify_all();
        if (!then) return;
        then(result_);
        {
            std::lock_guard lock(mutex_);
            telling_ = false;
        }
        changed_.notify_all();
    }
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    bool done_ = false, forgotten_ = false, telling_ = false;
    std::thread::id teller_;
    Result result_;
};

}  // namespace nue::legacy::host_sockets::host
