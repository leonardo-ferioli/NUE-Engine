#include "sync/descriptor_events.hpp"
#include "sync/event_queue.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"

#include "nue/core.h"

#include <atomic>

namespace nue::legacy::ps4::system::sync {
namespace {

FileEvents g_files{};
constexpr int32_t kReadable = 1, kWritable = 4, kFailed = 8, kHungUp = 16;  // Descriptor::poll
// What a socket has free, at least, when it calls itself writable: on the console, its low-water mark.
constexpr uint64_t kRoom = 2048;

}  // namespace

void set_file_events(const FileEvents& events) { g_files = events; }
void file_changed(int32_t number, uint32_t notes) { trigger_event(uint64_t(int64_t(number)), kFilterFile, notes, 0); }

Look look_at(int32_t number, bool to_write) {
    Look look;
    if (number < 0) { look.error = kEBADF; return look; }
    Descriptor d;
    if (services().find_descriptor(number, d)) {
        look.object = d.object;
        if (!d.poll) { look.error = kEINVAL; return look; }
        const int32_t state = d.poll(d.object, to_write ? kWritable : kReadable, 0);
        look.ended = (state & (kHungUp | kFailed)) != 0;
        look.ready = look.ended || (state & (to_write ? kWritable : kReadable));
        if (look.ready && !look.ended) look.bytes = to_write ? kRoom : 1;
        return look;
    }
    if (!g_files.bytes_left) {
        static std::atomic<bool> told{false};
        if (!told.exchange(true)) NUE_LOGW("ps4", "an event for descriptor %d, and nobody has told the event queues about files", int(number));
        look.error = kENOSYS;
        return look;
    }
    look.error = g_files.bytes_left(number, look.bytes);
    look.ready = !look.error && (to_write || look.bytes);
    if (to_write) look.bytes = 0;
    return look;
}

}  // namespace nue::legacy::ps4::system::sync
