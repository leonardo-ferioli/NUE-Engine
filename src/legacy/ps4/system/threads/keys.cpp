// Thread-specific data: 256 keys, whose numbers are used again after pthread_key_delete. A value belongs to the key that had the number when it was set, not to
// a later one.
#include "threads/functions.hpp"
#include "threads/life.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include <array>
#include <atomic>
#include <mutex>

namespace nue::legacy::ps4::system::threads {
namespace {

constexpr uint32_t kKeys = 256;
constexpr int kDestructorRounds = 4;                        // PTHREAD_DESTRUCTOR_ITERATIONS
struct Key {
    std::atomic<uint32_t> sequence{0};                      // odd while the key exists
    uint64_t destructor = 0;                                // under the lock
};
std::array<Key, kKeys> g_keys;
std::mutex g_mutex;

uint32_t sequence_of(int32_t key) { return key >= 0 && uint32_t(key) < kKeys ? g_keys[size_t(key)].sequence.load(std::memory_order_acquire) : 0; }

}  // namespace

int32_t pthread_key_create(int32_t* key, uint64_t destructor) {
    if (!key) return kEINVAL;
    std::lock_guard lock(g_mutex);
    for (uint32_t i = 0; i < kKeys; ++i) {
        Key& k = g_keys[i];
        if (k.sequence & 1) continue;
        k.destructor = destructor;
        ++k.sequence;
        *key = int32_t(i);
        return 0;
    }
    return kEAGAIN;
}
int32_t pthread_key_delete(int32_t key) {
    std::lock_guard lock(g_mutex);
    if (!(sequence_of(key) & 1)) return kEINVAL;
    ++g_keys[size_t(key)].sequence;
    return 0;
}
int32_t pthread_setspecific(int32_t key, uint64_t value) {
    const uint32_t sequence = sequence_of(key);
    if (!(sequence & 1)) return kEINVAL;
    Pthread& t = self();
    if (t.specific.empty()) {
        t.specific.resize(kKeys);
        t.specific_sequence.resize(kKeys);
    }
    t.specific[size_t(key)] = value;
    t.specific_sequence[size_t(key)] = sequence;
    return 0;
}
uint64_t pthread_getspecific(int32_t key) {
    const uint32_t sequence = sequence_of(key);
    if (!(sequence & 1)) return 0;
    const Pthread& t = self();
    return !t.specific.empty() && t.specific_sequence[size_t(key)] == sequence ? t.specific[size_t(key)] : 0;
}

// A destructor may set values again, of its own key or of others: another round then, up to four.
void run_key_destructors(X64Context& c, Pthread& t) {
    for (int round = 0; round < kDestructorRounds; ++round) {
        bool any = false;
        for (uint32_t i = 0; i < kKeys && !t.specific.empty(); ++i) {
            const uint64_t value = t.specific[i];
            t.specific[i] = 0;                              // the destructor finds nothing there: POSIX wants it so
            if (!value) continue;
            uint64_t destructor = 0;
            {
                std::lock_guard lock(g_mutex);
                if (t.specific_sequence[i] == g_keys[i].sequence) destructor = g_keys[i].destructor;
            }
            if (!destructor) continue;
            call_guest(c, destructor, value);
            any = true;
        }
        if (!any) return;
    }
}

}  // namespace nue::legacy::ps4::system::threads
