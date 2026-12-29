// Files in event queues (events.hpp).
#include "files/events.hpp"
#include "files/descriptors.hpp"

#include <atomic>

namespace nue::legacy::ps4::system::files {
namespace {

std::atomic<bool> g_watched{false};

int32_t bytes_left(int32_t number, uint64_t& bytes) {                    // the queue asks this when an event is added, and whenever it is waited for
    g_watched.store(true);
    const FileRef file = descriptors().get(number);
    if (!file) return kEBADF;
    bytes = uint64_t(file->left());
    return 0;
}

}  // namespace

void connect_events() { sync::set_file_events({&bytes_left}); }
bool watched() { return g_watched.load(std::memory_order_relaxed); }

void changed(const std::string& guest, uint32_t notes) {
    if (!watched()) return;
    for (const int32_t number : descriptors().numbers_of(guest)) sync::file_changed(number, notes);
}
void changed_in_folder(const std::string& guest, uint32_t notes) { if (watched()) changed(parent_of(guest), notes); }

}  // namespace nue::legacy::ps4::system::files
