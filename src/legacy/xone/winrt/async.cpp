// Events and asynchronous operations of the layer's own objects (winrt_events.hpp, winrt_async.hpp).
#include "nue_legacy/xone/winrt_async.hpp"
#include "nue_legacy/xone/winrt_events.hpp"

#include "nue/core.h"

#include <algorithm>
#include <atomic>

namespace nue::legacy::xone {
namespace {
constexpr HResult kIllegalDelegateAssignment = int32_t(0x80000018), kIllegalStateChange = int32_t(0x8000000D);
constexpr unsigned kInvoke = 3;                                 // of a delegate: after IUnknown
}  // namespace

static void tell(X64Context& c, const GuestRef& handler, void* sender, void* arguments) {
    const HResult r = call_method<HResult>(c, handler.get(), kInvoke, sender, arguments);
    if (r < 0) NUE_LOGW("xone", "a handler of an event answered %08x", unsigned(r));
}
HResult EventList::add(void* handler, int64_t* token) {
    if (!token) return E_Pointer;
    *token = 0;
    if (!handler) return E_InvalidArg;
    GuestRef kept = GuestRef::share(handler);
    std::lock_guard lock(mutex_);
    *token = ++next_;
    handlers_.emplace_back(*token, std::move(kept));
    return S_Ok;
}
HResult EventList::remove(int64_t token) {
    GuestRef gone;                                              // let go without the lock: the delegate's destructor is the title's code
    std::lock_guard lock(mutex_);
    const auto it = std::find_if(handlers_.begin(), handlers_.end(), [&](const auto& h) { return h.first == token; });
    if (it != handlers_.end()) { std::swap(gone, it->second); handlers_.erase(it); }
    return S_Ok;
}
void EventList::raise(X64Context& c, void* sender, void* arguments) {
    std::vector<GuestRef> now;
    { std::lock_guard lock(mutex_); for (const auto& h : handlers_) now.push_back(h.second); }
    for (const GuestRef& h : now) tell(c, h, sender, arguments);
}
bool EventList::raise_to(X64Context& c, int64_t token, void* sender, void* arguments) {
    GuestRef handler;
    { std::lock_guard lock(mutex_); for (const auto& h : handlers_) if (h.first == token) handler = h.second; }
    if (handler) tell(c, handler, sender, arguments);
    return bool(handler);
}

AsyncKind async_action() { return {"Windows.Foundation.IAsyncAction", {0x5A648006, 0x843A, 0x4DA9, {0x86, 0x5B, 0x9D, 0x26, 0xE5, 0xDF, 0xAD, 0x7B}}}; }
AsyncKind async_operation(std::string_view signature, std::string_view name) {
    return {"Windows.Foundation.IAsyncOperation`1<" + std::string(name.empty() ? signature : name) + ">", generic_iid("pinterface({9fc2b0bb-e446-44e2-aa61-9cab8f636af2};" + std::string(signature) + ")")};
}

static constexpr Guid kIidAsyncInfo{0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static uint32_t next_id() { static std::atomic<uint32_t> n{0}; return ++n; }
Async::Async(AsyncKind kind) : kind_(std::move(kind)), id_(next_id()) {
    Interface<IAsync>::vtable = vtable_named<Interface<IAsync>, NUE_XONE_IINSPECTABLE(Async), &Async::put_Completed, &Async::get_Completed, &Async::GetResults>("IAsyncOperation");
    Interface<IAsyncInfo>::vtable = vtable_named<Interface<IAsyncInfo>, NUE_XONE_IINSPECTABLE(Async), &Async::get_Id, &Async::get_Status, &Async::get_ErrorCode, &Async::Cancel, &Async::Close>("IAsyncInfo");
}
void* Async::query(const Guid& iid) {
    if (iid == kIidUnknown || iid == kIidInspectable || iid == kIidAgileObject || iid == kind_.iid) return static_cast<Interface<IAsync>*>(this);
    if (iid == kIidAsyncInfo) return static_cast<Interface<IAsyncInfo>*>(this);
    if (iid == kIidWeakReferenceSource) return static_cast<Interface<IWeakReferenceSource>*>(this);
    return nullptr;
}
HResult Async::GetIids(uint32_t* count, Guid** out) { const Guid all[] = {kind_.iid, kIidAsyncInfo}; return give_iids(all, 2, count, out); }
HResult Async::GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view(kind_.name)); return S_Ok; }

bool Async::end(X64Context& c, Status status, HResult code, Result result) {
    GuestRef handler;
    {
        std::lock_guard lock(mutex_);
        if (status_ != Status::Started) return false;
        status_ = status; code_ = code; result_ = std::move(result);
        handler = std::exchange(handler_, GuestRef());
    }
    if (!handler) return true;
    const GuestRef self = GuestRef::share(guest());             // the handler may let go of the last reference
    call_method<HResult>(c, handler.get(), kInvoke, guest(), int32_t(status));
    return true;
}
bool Async::complete(X64Context& c, HResult code, Result result) { return end(c, code < 0 ? Status::Error : Status::Completed, code, std::move(result)); }
HResult Async::put_Completed(X64Context& c, void* handler) {
    GuestRef kept = GuestRef::share(handler);
    Status now;
    {
        std::lock_guard lock(mutex_);
        if (handler_set_) return kIllegalDelegateAssignment;
        handler_set_ = true;
        if ((now = status_) == Status::Started) { handler_ = std::move(kept); return S_Ok; }
    }
    if (kept) call_method<HResult>(c, kept.get(), kInvoke, guest(), int32_t(now));
    return S_Ok;
}
HResult Async::get_Completed(void** out) {
    if (!out) return E_Pointer;
    GuestRef h;
    { std::lock_guard lock(mutex_); h = handler_; }
    *out = h.detach();
    return S_Ok;
}
HResult Async::GetResults(X64Context& c, void* out) {
    Result result;
    {
        std::lock_guard lock(mutex_);
        if (status_ == Status::Started) return E_IllegalMethodCall;
        if (status_ == Status::Canceled) return E_Abort;
        if (status_ == Status::Error) return code_;
        result = result_;
    }
    return result ? result(c, out) : S_Ok;
}
HResult Async::get_Id(uint32_t* out) { if (!out) return E_Pointer; *out = id_; return S_Ok; }
HResult Async::get_Status(int32_t* out) { if (!out) return E_Pointer; std::lock_guard lock(mutex_); *out = int32_t(status_); return S_Ok; }
HResult Async::get_ErrorCode(HResult* out) { if (!out) return E_Pointer; std::lock_guard lock(mutex_); *out = code_; return S_Ok; }
HResult Async::Cancel(X64Context& c) { if (end(c, Status::Canceled, E_Abort, {}) && on_cancel) on_cancel(); return S_Ok; }
HResult Async::Close() {
    Result gone;                                                // may hold references to the title's objects
    std::lock_guard lock(mutex_);
    if (status_ == Status::Started) return kIllegalStateChange;
    std::swap(gone, result_);
    return S_Ok;
}
}  // namespace nue::legacy::xone
