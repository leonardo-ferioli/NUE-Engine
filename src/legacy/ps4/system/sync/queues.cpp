// The event queues of the process and their numbers, which come from the table of descriptors: a title closes a queue like a file, and polls one.
#include "sync/event_queue.hpp"

#include "nue/core.h"

#include <map>
#include <shared_mutex>

namespace nue::legacy::ps4::system::sync {
namespace {

struct Queues {
    std::shared_mutex mutex;
    std::map<uint64_t, std::shared_ptr<EventQueue>> by_number;
};
Queues& queues() { static auto* q = new Queues; return *q; }

std::shared_ptr<EventQueue> find_object(const void* object) {
    Queues& q = queues();
    std::shared_lock lock(q.mutex);
    for (const auto& [number, queue] : q.by_number) if (queue.get() == object) return queue;
    return nullptr;
}
void remove_object(void* object) {
    std::shared_ptr<EventQueue> gone;
    {
        Queues& q = queues();
        std::unique_lock lock(q.mutex);
        for (auto it = q.by_number.begin(); it != q.by_number.end(); ++it) {
            if (it->second.get() != object) continue;
            gone = std::move(it->second);
            q.by_number.erase(it);
            break;
        }
    }
    if (gone) gone->close();
}

constexpr int32_t kReadable = 1, kHungUp = 16;                              // Descriptor::poll

int32_t poll_queue(void* object, int32_t wanted, int64_t timeout_us) {
    static thread_local int depth = 0;                                      // queues may look at each other in a circle
    const std::shared_ptr<EventQueue> queue = find_object(object);
    if (!queue) return kHungUp;
    if (!(wanted & kReadable) || depth >= 4) return 0;
    struct Inside { Inside() { ++depth; } ~Inside() { --depth; } } inside;
    const int64_t now = nue_time_ns();
    const int64_t deadline = timeout_us < 0 || timeout_us > (kForever - now) / 1000 ? kForever : now + timeout_us * 1000;
    const int32_t ready = queue->wait_ready(deadline);
    return ready < 0 ? kHungUp : ready ? kReadable : 0;
}

}  // namespace

int32_t add_queue(std::string name) {
    const auto queue = std::make_shared<EventQueue>(std::move(name));
    Descriptor d;
    d.object = queue.get();
    d.read = [](void*, void*, uint64_t) -> int64_t { return -kENXIO; };
    d.write = [](void*, const void*, uint64_t) -> int64_t { return -kENXIO; };
    d.poll = &poll_queue;
    d.control = [](void*, int32_t command, int64_t) -> int32_t { return command == 3 ? 2 : 0; };        // F_GETFL: for reading and writing
    d.close = &remove_object;
    const int32_t number = services().add_descriptor(d);
    if (number < 0) return number;
    Queues& q = queues();
    std::unique_lock lock(q.mutex);
    q.by_number[uint64_t(number)] = queue;
    return number;
}
std::shared_ptr<EventQueue> find_queue(uint64_t number) {
    Queues& q = queues();
    std::shared_lock lock(q.mutex);
    const auto it = q.by_number.find(number);
    return it == q.by_number.end() ? nullptr : it->second;
}
bool remove_queue(uint64_t number) {
    std::shared_ptr<EventQueue> gone;
    {
        Queues& q = queues();
        std::unique_lock lock(q.mutex);
        const auto it = q.by_number.find(number);
        if (it == q.by_number.end()) return false;
        gone = std::move(it->second);
        q.by_number.erase(it);
    }
    services().remove_descriptor(int32_t(number));
    gone->close();
    return true;
}
void trigger_event(uint64_t ident, int16_t filter, uint32_t fflags, uint64_t data) {
    Queues& q = queues();
    std::shared_lock lock(q.mutex);
    for (const auto& [number, queue] : q.by_number) queue->trigger(ident, filter, fflags, data);
}

}  // namespace nue::legacy::ps4::system::sync
