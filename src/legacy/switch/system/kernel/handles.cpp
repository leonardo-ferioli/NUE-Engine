// The title's table of handles.
#include "kernel/objects.hpp"

namespace nue::legacy::nx::kernel {
namespace {
constexpr size_t kMost = 1024;                  // what a title's NPDM can ask for
constexpr Handle kEnd = 0x40000000;             // a title keeps handles in the words of its locks, where bit 30 says that somebody waits
}  // namespace

Handle Handles::open(ObjectPtr object) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (table_.size() >= kMost) return 0;
    while (next_ == 0 || next_ >= kEnd || table_.count(next_) != 0) next_ = next_ + 1 < kEnd ? next_ + 1 : 1;
    const Handle handle = next_++;
    table_.emplace(handle, std::move(object));
    return handle;
}

ObjectPtr Handles::find(Handle handle) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = table_.find(handle);
    return it == table_.end() ? nullptr : it->second;
}

bool Handles::close(Handle handle) {
    ObjectPtr last;                             // goes after the lock: what it holds may have handles of its own
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = table_.find(handle);
    if (it == table_.end()) return false;
    last = std::move(it->second);
    table_.erase(it);
    return true;
}

}  // namespace nue::legacy::nx::kernel
