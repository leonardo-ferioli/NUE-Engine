// What the asynchronous methods of the Windows Runtime return: IAsyncAction, and IAsyncOperation<T> for any T.
//
//   Async* a = make<Async>(async_operation("i4"));                         // the signature of T, as generic_iid wants it
//   a->complete(c, S_Ok, [](X64Context&, void* out) { *static_cast<int32_t*>(out) = 7; return S_Ok; });     // now or later, from any guest thread
//   *out = a->guest();
#pragma once
#include "nue_legacy/xone/winrt.hpp"

#include <functional>

namespace nue::legacy::xone {

struct AsyncKind { std::string name; Guid iid; };
AsyncKind async_action();
AsyncKind async_operation(std::string_view signature, std::string_view name = {});       // `name`: of T, for GetRuntimeClassName; the signature without it

struct IAsync; struct IAsyncInfo;
class Async final : public RuntimeObject<Async, Interface<IAsync>, Interface<IAsyncInfo>> {
public:
    enum class Status : int32_t { Started = 0, Completed = 1, Canceled = 2, Error = 3 };
    using Result = std::function<HResult(X64Context& c, void* out)>;        // for GetResults, each time it is called

    explicit Async(AsyncKind kind);
    // Ends it and calls the title's handler; false when it had ended before (canceled). `code`: a failure is what GetResults returns.
    bool complete(X64Context& c, HResult code, Result result = {});
    std::function<void()> on_cancel;                                        // set before giving it to the title

    void* query(const Guid& iid);
    HResult GetIids(uint32_t* count, Guid** out);
    HResult GetRuntimeClassName(HString* out);
    HResult put_Completed(X64Context& c, void* handler);
    HResult get_Completed(void** out);
    HResult GetResults(X64Context& c, void* out);
    HResult get_Id(uint32_t* out);
    HResult get_Status(int32_t* out);
    HResult get_ErrorCode(HResult* out);
    HResult Cancel(X64Context& c);
    HResult Close();
private:
    bool end(X64Context& c, Status status, HResult code, Result result);
    const AsyncKind kind_;
    const uint32_t id_;
    std::mutex mutex_;
    Status status_ = Status::Started;
    HResult code_ = S_Ok;
    Result result_;
    GuestRef handler_;
    bool handler_set_ = false;
};

}  // namespace nue::legacy::xone
