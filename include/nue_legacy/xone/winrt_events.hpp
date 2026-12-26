// The events of the layer's Windows Runtime objects: a list of the title's delegates, called with (sender, arguments).
#pragma once
#include "nue_legacy/xone/winrt.hpp"

#include <utility>
#include <vector>

namespace nue::legacy::xone {

class EventList {
public:
    HResult add(void* handler, int64_t* token);                 // E_INVALIDARG without a handler
    HResult remove(int64_t token);                              // an unknown token is not an error
    bool empty() const { std::lock_guard lock(mutex_); return handlers_.empty(); }
    // Calls the handlers there are now, in the order they came; one may add or remove others. What they return is only logged, as the rest must be called anyway.
    void raise(X64Context& c, void* sender, void* arguments);
    // Calls only the handler with that token. false: it is not there, or not any more.
    bool raise_to(X64Context& c, int64_t token, void* sender, void* arguments);
private:
    mutable std::mutex mutex_;
    std::vector<std::pair<int64_t, GuestRef>> handlers_;
    int64_t next_ = 0;
};

}  // namespace nue::legacy::xone
