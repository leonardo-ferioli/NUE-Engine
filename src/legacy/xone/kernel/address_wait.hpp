// Waiting for a word of memory to change: the base of critical sections and slim locks, which live in the guest's memory and are never destroyed there.
#pragma once
#include <atomic>
#include <cstdint>
namespace nue::legacy::xone::kernel {
// Returns when the word is no longer `seen`, when it is woken, now and then without a reason, or (false) when `timeout_ns` (< 0: never) has passed.
bool wait_address(const std::atomic<int32_t>& word, int32_t seen, int64_t timeout_ns = -1);
void wake_one(const std::atomic<int32_t>& word);
void wake_all(const std::atomic<int32_t>& word);
}  // namespace nue::legacy::xone::kernel
