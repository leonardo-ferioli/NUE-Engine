#include "crt/cancellation.hpp"
#include "crt/crt.hpp"
#include "cxx/types.hpp"
#include "kernel/address_wait.hpp"
#include "kernel/api.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <new>

namespace nue::legacy::xone::crt {

// A title may derive its own from this one and register it: the places are msvcr110's.
struct Registration {
    enum State : int32_t { kWaiting, kGone, kRemoved, kCalled };        // or the number of the thread that is calling it, a multiple of 4
    const uint64_t* vtable;                                 // destructor, _Destroy, _Exec
    std::atomic<int32_t> references;
    int32_t unused;
    std::atomic<int32_t> state;
    int32_t unused2;
    void* unused3;
    TokenState* token;
    void* unused4[2];
    uint64_t function;
    void* data;
};
static_assert(offsetof(TokenState, canceled) == 0x10 && offsetof(Registration, state) == 0x10 && offsetof(Registration, token) == 0x20 && offsetof(Registration, function) == 0x38 && sizeof(Registration) == 0x48);

namespace {
constexpr unsigned kDestroy = 1, kExecute = 2;

template <class T> void let_go_of(X64Context& c, T* o) { if (o->references.fetch_sub(1, std::memory_order_acq_rel) == 1) call_guest<void>(c, o->vtable[kDestroy], o); }

Registration* registration_destructor(Registration* r, uint32_t flags) { if (flags & 1) release(r); return r; }
void registration_destroy(Registration* r) { release(r); }
void registration_execute(X64Context& c, Registration* r) { call_guest<void>(c, r->function, r->data); }

void invoke(X64Context& c, Registration* r) {
    const auto me = int32_t(kernel::GetCurrentThreadId());
    int32_t seen = Registration::kWaiting;
    if (r->state.compare_exchange_strong(seen, me, std::memory_order_acq_rel)) {
        call_guest<void>(c, r->vtable[kExecute], r);
        r->state.store(Registration::kCalled, std::memory_order_release);
        kernel::wake_all(r->state);                         // remove() may be waiting for it
    }
    let_go_of(c, r);
}

TokenState* token_destructor(X64Context& c, TokenState* t, uint32_t flags) {
    const std::vector<Registration*> left = std::move(t->registrations);
    for (Registration* r : left) { r->state.store(Registration::kRemoved, std::memory_order_release); let_go_of(c, r); }
    t->~TokenState();
    if (flags & 1) release(t);
    return t;
}
void token_destroy(X64Context& c, TokenState* t) { token_destructor(c, t, 1); }
TokenState* token_new() {
    static const uint64_t* table = cxx::functions(cxx::locator({{".?AV_CancellationTokenState@details@Concurrency@@", 0}, {".?AV_RefCounterBase@details@Concurrency@@", 0}}),
                                                  {host<&token_destructor>("~_CancellationTokenState"), host<&token_destroy>("_CancellationTokenState::_Destroy")});
    void* p = allocate(sizeof(TokenState));
    if (!p) return nullptr;
    auto* t = new (p) TokenState;
    t->vtable = table;
    return t;
}

void token_cancel(X64Context& c, TokenState* t) {
    int32_t seen = 0;
    if (!t->canceled.compare_exchange_strong(seen, 1, std::memory_order_acq_rel)) return;
    std::vector<Registration*> now;
    { std::lock_guard lock(t->mutex); now.swap(t->registrations); }
    for (Registration* r : now) invoke(c, r);
    t->canceled.store(2, std::memory_order_release);
}

void add(X64Context& c, TokenState* t, Registration* r) {
    r->state.store(Registration::kWaiting, std::memory_order_relaxed);
    r->references.fetch_add(1, std::memory_order_relaxed);
    r->token = t;
    {
        std::lock_guard lock(t->mutex);                     // cancel() sets the word before it takes the list
        if (!t->canceled.load(std::memory_order_acquire)) { t->registrations.push_back(r); return; }
    }
    invoke(c, r);                                           // too late: at once, in this thread
}
Registration* add_function(X64Context& c, TokenState* t, uint64_t function, void* data, int32_t references) {
    static const uint64_t* table = cxx::functions(cxx::locator({{".?AVCancellationTokenRegistration_TaskProc@details@Concurrency@@", 0}, {".?AV_CancellationTokenRegistration@details@Concurrency@@", 0}, {".?AV_RefCounterBase@details@Concurrency@@", 0}}),
                                                  {host<&registration_destructor>("~_CancellationTokenRegistration"), host<&registration_destroy>("_CancellationTokenRegistration::_Destroy"), host<&registration_execute>("_CancellationTokenRegistration::_Exec")});
    auto* r = new (allocate(sizeof(Registration))) Registration{};
    r->vtable = table;
    r->references = references;
    r->function = function;
    r->data = data;
    add(c, t, r);
    return r;
}

// When it returns, the callback has ended or will not be called; unless it is the callback that removes itself.
void remove(X64Context& c, TokenState* t, Registration* r) {
    bool found;
    {
        std::lock_guard lock(t->mutex);
        const auto it = std::find(t->registrations.begin(), t->registrations.end(), r);
        if ((found = it != t->registrations.end())) t->registrations.erase(it);
    }
    if (found) { r->state.store(Registration::kRemoved, std::memory_order_release); let_go_of(c, r); return; }
    int32_t seen = Registration::kWaiting;                  // cancel() took it and has not come to it yet
    if (r->state.compare_exchange_strong(seen, Registration::kGone, std::memory_order_acq_rel)) return;
    if (seen <= Registration::kCalled || seen == int32_t(kernel::GetCurrentThreadId())) return;
    while (r->state.load(std::memory_order_acquire) == seen) kernel::wait_address(r->state, seen);
}

#define E1(name, function) NUE_CRT_AS(name, function, Done, "")
#define TOKEN(name) "@_CancellationTokenState@details@Concurrency@@" name
const Export kExports[] = {
    E1("?_NewTokenState" TOKEN("SAPEAV123@XZ"), token_new), E1("?_Cancel" TOKEN("QEAAXXZ"), token_cancel), E1("?_RegisterCallback" TOKEN("QEAAPEAV_CancellationTokenRegistration@23@P6AXPEAX@Z0H@Z"), add_function),
    E1("?_RegisterCallback" TOKEN("QEAAXPEAV_CancellationTokenRegistration@23@@Z"), add), E1("?_DeregisterCallback" TOKEN("QEAAXPEAV_CancellationTokenRegistration@23@@Z"), remove),
};
}  // namespace

void let_go(X64Context& c, TokenState* t) { if (is_token(t)) let_go_of(c, t); }
void add_cancellation() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
