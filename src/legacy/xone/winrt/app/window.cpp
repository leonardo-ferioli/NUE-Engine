// CoreWindow: the title's only window, as large as the screen.
#include "winrt/app/app.hpp"

namespace nue::legacy::xone {
namespace app {
namespace {
struct ICoreWindowStatic;
class WindowFactory final : public RuntimeObject<WindowFactory, Interface<ICoreWindowStatic>> {
public:
    static constexpr const char* kName = "Windows.UI.Core.CoreWindow";
    static constexpr Guid kIids[] = {{0x4D239005, 0x3C2A, 0x41B1, {0x90, 0x22, 0x53, 0x6B, 0xB9, 0xCF, 0x93, 0xB1}}};
    WindowFactory() { Interface<ICoreWindowStatic>::vtable = vtable_named<Interface<ICoreWindowStatic>, NUE_XONE_IINSPECTABLE(WindowFactory), &WindowFactory::GetForCurrentThread>("ICoreWindowStatic"); }
    HResult GetForCurrentThread(void** out) {
        if (!out) return E_Pointer;
        *out = nullptr;
        if (dispatcher().here()) { window().AddRef(); *out = window().guest(); }
        return S_Ok;
    }
};
HResult window_factory(X64Context&, const Guid& iid, void** out) { static auto* f = make<WindowFactory>(); return f->QueryInterface(&iid, out); }
}  // namespace

Window& window() { static auto* w = make<Window>(&dispatcher()); return *w; }

#define EVENT(which) &Window::add<which>, &Window::remove<which>
Window::Window(Dispatcher* dispatcher) : dispatcher_(dispatcher) {
    Interface<ICoreWindow>::vtable = vtable_named<Interface<ICoreWindow>, NUE_XONE_IINSPECTABLE(Window), &Window::get_Bounds, &Window::get_Dispatcher, &Window::get_IsInputEnabled, &Window::put_IsInputEnabled, &Window::get_Visible,
        &Window::Activate, &Window::Close, &Window::GetKeyState, &Window::GetKeyState, EVENT(Activated), EVENT(CharacterReceived), EVENT(Closed), EVENT(InputEnabled), EVENT(KeyDown), EVENT(KeyUp),
        EVENT(Unknown27), EVENT(Unknown29), EVENT(Unknown31), EVENT(Unknown33), EVENT(VisibilityChanged)>("ICoreWindow");
}
#undef EVENT

void Window::show(X64Context& c, bool visible) {
    if (visible_.exchange(visible) == visible) return;
    const GuestRef a = GuestRef::take(visibility_arguments(visible));
    events_[VisibilityChanged].raise(c, guest(), a.get());
}
void Window::activate(X64Context& c, bool active) {
    if (active_.exchange(active) == active) return;
    const GuestRef a = GuestRef::take(window_activated_arguments(active ? 0 : 1));
    events_[Activated].raise(c, guest(), a.get());
}
void Window::close(X64Context& c) {
    if (closed_.exchange(true)) return;
    const GuestRef a = GuestRef::take(window_arguments());
    events_[Closed].raise(c, guest(), a.get());
    dispatcher_->quit();
}

HResult Window::get_Bounds(Rect* out) { if (!out) return E_Pointer; *out = {0, 0, configuration().window_width, configuration().window_height}; return S_Ok; }
HResult Window::get_Dispatcher(void** out) { if (!out) return E_Pointer; dispatcher_->AddRef(); *out = dispatcher_->guest(); return S_Ok; }
HResult Window::get_IsInputEnabled(bool* out) { if (!out) return E_Pointer; *out = input_; return S_Ok; }
HResult Window::put_IsInputEnabled(bool value) { input_ = value; return S_Ok; }
HResult Window::get_Visible(bool* out) { if (!out) return E_Pointer; *out = visible_; return S_Ok; }
HResult Window::Activate() { dispatcher_->post([this](X64Context& c) { show(c, true); activate(c, true); }); return S_Ok; }
HResult Window::Close() { dispatcher_->post([this](X64Context& c) { close(c); }); return S_Ok; }
HResult Window::GetKeyState(int32_t, uint32_t* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }       // no keyboard

void add_window() { add_runtime_class("Windows.UI.Core.CoreWindow", &window_factory); }
}  // namespace app

void set_window_visible(bool visible) { app::dispatcher().post([visible](X64Context& c) { app::window().show(c, visible); }); }
void set_window_active(bool active) { app::dispatcher().post([active](X64Context& c) { app::window().activate(c, active); }); }
void close_window() { app::window().Close(); }
void* core_window() { return app::window().guest(); }
}  // namespace nue::legacy::xone
