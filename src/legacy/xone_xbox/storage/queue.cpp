#include "storage/queue.hpp"
#include "kernel/kernel.hpp"
#include "module.hpp"
#include "nue_legacy/xone/system.hpp"
#include "system/user.hpp"

#include <deque>

namespace nue::legacy::xone::xbox::storage {
namespace {
struct Queue {
    std::mutex mutex;
    std::deque<std::function<void()>> waiting;
    bool busy = false;
    Store store{configuration().save_root + system::User::kXboxUserId + "/", g_config.save_quota};
    void add(std::function<void()> work) {
        std::lock_guard lock(mutex);
        waiting.push_back(std::move(work));
        if (!std::exchange(busy, true)) kernel::run_async([this] { drain(); });
    }
    void drain() {
        for (;;) {
            std::function<void()> work;
            {
                std::lock_guard lock(mutex);
                if (waiting.empty()) { busy = false; return; }
                work = std::move(waiting.front());
                waiting.pop_front();
            }
            work();
        }
    }
};
Queue& queue() { static Queue* q = new Queue; return *q; }
}  // namespace

HResult start(AsyncKind kind, std::function<Outcome(Store&)> work, void** out) {
    if (!out) return E_Pointer;
    Async* a = make<Async>(std::move(kind));
    a->AddRef();                                            // the work's
    *out = a->guest();
    queue().add([a, work = std::move(work)] {
        Outcome done = work(queue().store);
        kernel::run_async([a, done = std::move(done)] { a->complete(current(), done.code, done.result); a->Release(); });
    });
    return S_Ok;
}

// The codes that Windows documents for its GameSaveErrorStatus, the same system on the PC.
HResult code_of(Result r) {
    switch (r) {
        case Result::Ok: return S_Ok;
        case Result::NotFound: return int32_t(0x80830008);  // BlobNotFound
        case Result::NoRoom: return int32_t(0x80830006);    // QuotaExceeded
        case Result::Failed: break;
    }
    return int32_t(0x80830003);                             // OutOfLocalStorage
}

}  // namespace nue::legacy::xone::xbox::storage
