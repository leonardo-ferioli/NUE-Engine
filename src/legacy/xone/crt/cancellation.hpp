// Concurrency::cancellation_token, as msvcr110 has it. The title's part of ppltasks.h counts references and reads `canceled` by itself, and calls the second
// virtual function when it lets go of the last one.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

#include <mutex>
#include <vector>

namespace nue::legacy::xone::crt {

struct Registration;
struct TokenState {
    const uint64_t* vtable;                                 // destructor, _Destroy
    std::atomic<int32_t> references{1};
    int32_t unused = 0;
    std::atomic<int32_t> canceled{0};                       // 1: its callbacks are being called, 2: done
    std::mutex mutex;
    std::vector<Registration*> registrations;               // in order, each with a reference
};
inline bool is_token(const TokenState* t) { return reinterpret_cast<uint64_t>(t) > 2; }        // 2: "none", also when whoever makes the task has one
inline bool is_canceled(const TokenState* t) { return is_token(t) && t->canceled.load(std::memory_order_acquire); }
inline void hold(TokenState* t) { if (is_token(t)) t->references.fetch_add(1, std::memory_order_relaxed); }
void let_go(X64Context& c, TokenState* t);

}  // namespace nue::legacy::xone::crt
