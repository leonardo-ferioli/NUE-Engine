// Windows.ApplicationModel.Core and Windows.UI.Core as the console has them. The host's side is app_model.hpp.
//
// The console's CoreWindow answers to the identifier of the one in Windows, but its table of functions is shorter: there is no pointer, no direction of the text.
// The places used here are the ones titles call; the four pairs whose event is not known keep the handlers and never call them.
#pragma once
#include "kernel/kernel.hpp"
#include "nue_legacy/xone/app_model.hpp"
#include "nue_legacy/xone/winrt_async.hpp"
#include "nue_legacy/xone/winrt_events.hpp"

#include <deque>
#include <thread>

namespace nue::legacy::xone::app {

struct ICoreDispatcher; struct ICoreAcceleratorKeys;
class Dispatcher final : public RuntimeObject<Dispatcher, Interface<ICoreDispatcher>, Interface<ICoreAcceleratorKeys>> {
public:
    using Work = std::function<void(X64Context&)>;
    enum Option : int32_t { OneAndAllPending = 0, OneIfPresent = 1, UntilQuit = 2, AllIfPresent = 3 };
    enum Priority : int32_t { Idle = -2, Low = -1, Normal = 0, High = 1 };
    static constexpr const char* kName = "Windows.UI.Core.CoreDispatcher";
    static constexpr Guid kIids[] = {{0x60DB2FA8, 0xB705, 0x4FDE, {0xA7, 0xD6, 0xEB, 0xBB, 0x18, 0x91, 0xD3, 0x9E}}, {0x9FFDF7F5, 0xB8C9, 0x4EF0, {0xB7, 0xD2, 0x1D, 0xE6, 0x26, 0x56, 0x1F, 0xC8}}};
    Dispatcher();
    void attach() { thread_.store(std::this_thread::get_id()); }                // the title's window belongs to the calling thread
    bool here() const { return thread_.load() == std::this_thread::get_id(); }
    void post(Work work, int32_t priority = Normal);
    void quit();

    HResult get_HasThreadAccess(bool* out);
    HResult ProcessEvents(X64Context& c, int32_t option);
    HResult RunAsync(X64Context& c, int32_t priority, void* handler, void** out);
    HResult RunIdleAsync(X64Context& c, void* handler, void** out);
    HResult add_AcceleratorKeyActivated(void* handler, int64_t* token);
    HResult remove_AcceleratorKeyActivated(int64_t token);
private:
    bool take(Work& out);
    HResult queue(X64Context& c, int32_t priority, void* handler, bool idle, void** out);
    std::atomic<std::thread::id> thread_;
    std::mutex mutex_;
    std::deque<Work> work_[4];                                  // by priority, the highest first
    bool quit_ = false;
    kernel::Event ready_{false, false};
    EventList keys_;
};

struct Rect { float x, y, width, height; };
struct ICoreWindow;
class Window final : public RuntimeObject<Window, Interface<ICoreWindow>> {
public:
    static constexpr const char* kName = "Windows.UI.Core.CoreWindow";
    static constexpr Guid kIids[] = {{0x79B9D5F2, 0x879E, 0x4B89, {0xB7, 0x98, 0x79, 0xE4, 0x75, 0x98, 0x03, 0x0C}}};
    enum Which { Activated, CharacterReceived, Closed, InputEnabled, KeyDown, KeyUp, Unknown27, Unknown29, Unknown31, Unknown33, VisibilityChanged, kEvents };
    explicit Window(Dispatcher* dispatcher);
    void show(X64Context& c, bool visible);
    void activate(X64Context& c, bool active);
    void close(X64Context& c);

    HResult get_Bounds(Rect* out);
    HResult get_Dispatcher(void** out);
    HResult get_IsInputEnabled(bool* out);
    HResult put_IsInputEnabled(bool value);
    HResult get_Visible(bool* out);
    HResult Activate();
    HResult Close();
    HResult GetKeyState(int32_t key, uint32_t* out);
    template <int Event> HResult add(void* handler, int64_t* token) { return events_[Event].add(handler, token); }
    template <int Event> HResult remove(int64_t token) { return events_[Event].remove(token); }
private:
    Dispatcher* const dispatcher_;
    EventList events_[kEvents];
    std::atomic<bool> visible_{false}, input_{true}, active_{false}, closed_{false};
};

struct ICoreApplicationView;
class View final : public RuntimeObject<View, Interface<ICoreApplicationView>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.Core.CoreApplicationView";
    static constexpr Guid kIids[] = {{0x638BB2DB, 0x451D, 0x4661, {0xB0, 0x99, 0x41, 0x4F, 0x34, 0xFF, 0xB9, 0xF1}}};
    View();
    HResult get_CoreWindow(void** out);
    HResult add_Activated(void* handler, int64_t* token) { return activated.add(handler, token); }
    HResult remove_Activated(int64_t token) { return activated.remove(token); }
    HResult get_IsMain(bool* out) { if (!out) return E_Pointer; *out = true; return S_Ok; }
    HResult get_IsHosted(bool* out) { if (!out) return E_Pointer; *out = false; return S_Ok; }
    EventList activated;
};

// One of each while the program runs.
Dispatcher& dispatcher();
Window& window();
View& view();

// The arguments of the events; one reference each, the caller's.
void* window_activated_arguments(int32_t state);                // 0 by code, 1 deactivated
void* visibility_arguments(bool visible);
void* window_arguments();
void* launch_arguments(std::string_view text);
class Suspension {                                              // the title may ask for time (GetDeferral); `ready` is set when nobody needs more
public:
    explicit Suspension(int64_t deadline) : deadline(deadline) {}
    void begin() { ++pending_; }
    void end() { if (--pending_ == 0) kernel::set_event(ready); }
    const int64_t deadline;                                     // 100 ns since 1601
    kernel::Event ready{true, false};
private:
    std::atomic<int> pending_{0};
};
void* suspending_arguments(std::shared_ptr<Suspension> state);

void add_window(); void add_application(); void add_package();
}  // namespace nue::legacy::xone::app
