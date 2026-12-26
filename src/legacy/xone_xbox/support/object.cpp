#include "support/object.hpp"
#include "kernel/kernel.hpp"

#include "nue/core.h"

#include <set>

namespace nue::legacy::xone::xbox {

void report_question(const char* class_name, const Guid& iid) {
    static constexpr Guid kMarshal{0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};           // asked of every object; the answer is no
    if (iid == kMarshal) return;
    static std::mutex mutex;
    static std::set<std::pair<const char*, std::string>> told;
    const std::string text = text_of(iid);
    std::lock_guard lock(mutex);
    if (told.insert({class_name, text}).second) NUE_LOGI("xone", "%s has no interface %s here", class_name, text.c_str());
}

HResult fail_later(AsyncKind kind, HResult code, void** out) {
    if (!out) return E_Pointer;
    Async* a = make<Async>(std::move(kind));
    a->AddRef();                                                                                // the other thread's
    *out = a->guest();
    kernel::run_async([a, code] { a->complete(current(), code); a->Release(); });
    return S_Ok;
}

}  // namespace nue::legacy::xone::xbox
