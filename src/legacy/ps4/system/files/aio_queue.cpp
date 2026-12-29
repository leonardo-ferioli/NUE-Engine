// The line of asynchronous requests (aio_queue.hpp).
#include "files/aio_queue.hpp"
#include "files/descriptors.hpp"
#include "nue_legacy/ps4/system/system.hpp"

#include "nue/core.h"

#include <algorithm>
#include <thread>

namespace nue::legacy::ps4::system::files {
namespace {

// The title watches this word without asking anybody, and reads the rest once it says that the command is over.
void tell(AioResult* result, uint32_t state) { __atomic_store_n(&result->state, state, __ATOMIC_RELEASE); }
void tell(AioResult* result, int64_t value, uint32_t state) {
    result->value = value;
    tell(result, state);
}

int64_t perform(const FileRef& file, Way way, const AioCommand& c) {
    if (!file) return -kEBADF;
    if (file->foreign()) return -kESPIPE;
    if (c.offset < 0 || c.bytes < 0) return -kEINVAL;
    const Iovec piece{c.buffer, uint64_t(c.bytes)};
    return transfer(file, way, &piece, 1, c.offset);
}

}  // namespace

void AioQueue::submit(const AioCommand* commands, int32_t count, int32_t priority, Way way, int32_t* ids, bool one_each) {
    std::lock_guard lock(mutex_);
    if (!one_each) add(commands, count, priority, way, ids);
    else for (int32_t i = 0; i < count; ++i) add(commands + i, 1, priority, way, ids + i);
    for (const uint32_t wanted = std::clamp(system_configuration().io_threads, 1u, 64u); threads_ < wanted; ++threads_) {
        std::thread([this] { work(); }).detach();                        // they stay until the program ends
    }
    work_.notify_all();
}

void AioQueue::add(const AioCommand* commands, int32_t count, int32_t priority, Way way, int32_t* id) {
    auto r = std::make_shared<Request>();
    r->way = way;
    r->steps.resize(size_t(count));
    for (int32_t i = 0; i < count; ++i) {
        r->steps[size_t(i)] = {commands[i], descriptors().get(commands[i].descriptor)};
        tell(commands[i].result, 0, kAioSubmitted);
    }
    do last_id_ = last_id_ == INT32_MAX ? 1 : last_id_ + 1; while (requests_.count(last_id_));    // 0 is nobody's
    *id = last_id_;
    r->place = {-int64_t(priority), ++arrivals_};
    requests_[last_id_] = r;
    line_[r->place] = r;
}

AioQueue::RequestRef AioQueue::find(int32_t id) const {
    const auto it = requests_.find(id);
    return it == requests_.end() ? nullptr : it->second;
}

void AioQueue::end_if_done(Request& r) {
    if (r.running || r.next < r.steps.size() || r.ended()) return;
    r.state = r.cancelled ? kAioAborted : kAioCompleted;
    wake_all(waiting_);
}

void AioQueue::work() {
    nue_thread_set_current_name("ps4 aio");
    std::unique_lock lock(mutex_);
    for (;;) {
        work_.wait(lock, [this] { return !line_.empty(); });
        const RequestRef r = line_.begin()->second;
        const Step step = std::move(r->steps[r->next]);                  // its file goes with it: a closed one is not kept until the title deletes the request
        if (++r->next == r->steps.size()) line_.erase(line_.begin());
        ++r->running;
        r->state = kAioProcessing;
        tell(step.command.result, kAioProcessing);
        lock.unlock();
        const int64_t value = perform(step.file, r->way, step.command);
        tell(step.command.result, value < 0 ? int64_t(kernel_error(int32_t(-value))) : value, kAioCompleted);
        lock.lock();
        --r->running;
        end_if_done(*r);
    }
}

bool AioQueue::states(const int32_t* ids, int32_t count, uint32_t* states) {
    std::lock_guard lock(mutex_);
    bool all = true;
    for (int32_t i = 0; i < count; ++i) {
        const RequestRef r = find(ids[i]);
        states[i] = r ? r->state : 0;
        all &= r != nullptr;
    }
    return all;
}

bool AioQueue::cancel(const int32_t* ids, int32_t count, uint32_t* states) {
    std::lock_guard lock(mutex_);
    bool all = true;
    for (int32_t i = 0; i < count; ++i) {
        const RequestRef r = find(ids[i]);
        states[i] = 0;
        if (!r) { all = false; continue; }
        if (r->next < r->steps.size()) {
            line_.erase(r->place);
            r->cancelled = true;
            for (; r->next < r->steps.size(); ++r->next) {
                Step& step = r->steps[r->next];
                step.file.reset();
                tell(step.command.result, kernel_error(kECANCELED), kAioAborted);
            }
            end_if_done(*r);
        }
        states[i] = r->state;
    }
    return all;
}

bool AioQueue::forget(const int32_t* ids, int32_t count, int32_t* results) {
    std::lock_guard lock(mutex_);
    bool all = true;
    for (int32_t i = 0; i < count; ++i) {
        const bool known = requests_.erase(ids[i]) != 0;
        results[i] = known ? 0 : kernel_error(kEINVAL);
        all &= known;
    }
    return all;
}

int32_t AioQueue::wait(const int32_t* ids, int32_t count, uint32_t* states, AioWaitMode mode, int64_t deadline) {
    Pthread& t = self();
    std::vector<RequestRef> wanted;
    {
        std::lock_guard lock(mutex_);
        for (int32_t i = 0; i < count; ++i) {
            wanted.push_back(find(ids[i]));
            if (!wanted.back()) return kEINVAL;
        }
    }
    for (bool late = false;;) {
        Waiter w(t);
        {
            std::lock_guard lock(mutex_);
            const auto ended = std::count_if(wanted.begin(), wanted.end(), [](const RequestRef& r) { return r->ended(); });
            const bool enough = mode == kAioWaitAll ? size_t(ended) == wanted.size() : ended > 0;
            if (enough || late) {
                for (size_t i = 0; i < wanted.size(); ++i) states[i] = wanted[i]->state;
                return enough ? 0 : kETIMEDOUT;
            }
            waiting_.push(w);
        }
        LeaveQueue leave(mutex_, waiting_, w);
        const Parked how = park(w, deadline);
        if (how == Parked::Woken) continue;
        leave.now();
        late = how == Parked::TimedOut;
        checkpoint(t);
    }
}

AioQueue& aio_queue() { static auto* q = new AioQueue; return *q; }

}  // namespace nue::legacy::ps4::system::files
