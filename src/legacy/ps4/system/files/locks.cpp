// flock: whole files locked by whoever opened them. A lock belongs to the open file, not to its number or its thread, and goes when the last number that
// leads to it is closed. The same file by another name of capitals is the same file.
#include "files/descriptors.hpp"
#include "files/functions.hpp"
#include "threads/wait_queue.hpp"

#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace nue::legacy::ps4::system::files {
namespace {

struct Holders { const File* alone = nullptr; std::vector<const File*> together; };
struct Locks { std::mutex mutex; std::map<std::string, Holders> held; WaitQueue waiting; };       // those who wait look again whenever any lock goes
Locks& locks() { static auto* l = new Locks; return *l; }

// Under the lock of the table. True: it had something.
bool let_go(Locks& l, const File& file) {
    const auto it = l.held.find(folded(file.guest()));
    if (it == l.held.end()) return false;
    Holders& h = it->second;
    const bool had = h.alone == &file || std::find(h.together.begin(), h.together.end(), &file) != h.together.end();
    if (h.alone == &file) h.alone = nullptr;
    h.together.erase(std::remove(h.together.begin(), h.together.end(), &file), h.together.end());
    if (!h.alone && h.together.empty()) l.held.erase(it);
    return had;
}
bool take(Locks& l, const File& file, bool alone) {
    Holders& h = l.held[folded(file.guest())];
    const bool others_read = std::any_of(h.together.begin(), h.together.end(), [&](const File* f) { return f != &file; });
    if ((h.alone && h.alone != &file) || (alone && others_read)) return false;
    h.alone = alone ? &file : nullptr;
    h.together.erase(std::remove(h.together.begin(), h.together.end(), &file), h.together.end());
    if (!alone) h.together.push_back(&file);
    return true;
}

int64_t lock_number(int32_t d, int32_t operation) {
    cancellation_point(self());
    const FileRef file = descriptors().get(d);
    return file ? lock_file(file, operation) : -kEBADF;
}

}  // namespace

File::~File() {
    if (!locked.load()) return;
    Locks& l = locks();
    std::lock_guard lock(l.mutex);
    if (let_go(l, *this)) wake_all(l.waiting);
}

int64_t lock_file(const FileRef& file, int32_t operation) {
    if (file->foreign() || file->guest().empty()) return -kEOPNOTSUPP;
    const bool alone = (operation & kLockExclusive) != 0;
    if (!(operation & (kUnlock | kLockExclusive | kLockShared))) return -kEBADF;                  // FreeBSD's answer
    Locks& l = locks();
    Pthread& t = self();
    if (operation & kUnlock) {
        std::lock_guard lock(l.mutex);
        if (let_go(l, *file)) wake_all(l.waiting);
        return 0;
    }
    file->locked.store(true);
    for (;;) {
        Waiter w(t);
        {
            std::lock_guard lock(l.mutex);
            const bool exclusive_before = l.held[folded(file->guest())].alone == file.get();
            if (take(l, *file, alone)) {
                if (exclusive_before && !alone) wake_all(l.waiting);     // others may read again
                return 0;
            }
            if (operation & kLockNonBlock) return -kEAGAIN;
            if (let_go(l, *file)) wake_all(l.waiting);                   // two readers that both want to be alone would wait for each other
            l.waiting.push(w);
        }
        LeaveQueue leave(l.mutex, l.waiting, w);
        if (park(w) == Parked::Interrupted) {
            leave.now();
            cancellation_point(t);
        }
    }
}

int32_t sceKernelFlock(int32_t d, int32_t operation) { return kernel(lock_number(d, operation)); }
int32_t flock(int32_t d, int32_t operation) { return posix(lock_number(d, operation)); }

}  // namespace nue::legacy::ps4::system::files
