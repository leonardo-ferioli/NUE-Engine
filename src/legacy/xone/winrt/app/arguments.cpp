// The arguments of the events of the application and its window: small objects that only hold values.
#include "winrt/app/app.hpp"

namespace nue::legacy::xone::app {
namespace {
struct IWindowActivated; struct IWindowArguments; struct IVisibility; struct IActivated; struct ILaunch; struct ISuspending; struct IOperation; struct IDeferral;
constexpr Guid kIidWindowArguments{0x272B1EF3, 0xC633, 0x4DA5, {0xA2, 0x6C, 0xC6, 0xD0, 0xF5, 0x6B, 0x29, 0xDA}};

class Handled : public Interface<IWindowArguments> {                                           // ICoreWindowEventArgs
public:
    HResult get_Handled(bool* out) { if (!out) return E_Pointer; *out = handled_; return S_Ok; }
    HResult put_Handled(bool value) { handled_ = value; return S_Ok; }
private:
    std::atomic<bool> handled_{false};
};
class WindowActivated final : public RuntimeObject<WindowActivated, Interface<IWindowActivated>, Handled> {
public:
    static constexpr const char* kName = "Windows.UI.Core.WindowActivatedEventArgs";
    static constexpr Guid kIids[] = {{0x179D65E7, 0x4658, 0x4CB6, {0xAA, 0x13, 0x41, 0xD0, 0x94, 0xEA, 0x25, 0x5E}}, kIidWindowArguments};
    explicit WindowActivated(int32_t state) : state_(state) {
        Interface<IWindowActivated>::vtable = vtable_named<Interface<IWindowActivated>, NUE_XONE_IINSPECTABLE(WindowActivated), &WindowActivated::get_State>("IWindowActivatedEventArgs");
        Interface<IWindowArguments>::vtable = vtable_named<Interface<IWindowArguments>, NUE_XONE_IINSPECTABLE(WindowActivated), &WindowActivated::get_Handled, &WindowActivated::put_Handled>("ICoreWindowEventArgs");
    }
    HResult get_State(int32_t* out) { if (!out) return E_Pointer; *out = state_; return S_Ok; }
private:
    const int32_t state_;
};
class Visibility final : public RuntimeObject<Visibility, Interface<IVisibility>, Handled> {
public:
    static constexpr const char* kName = "Windows.UI.Core.VisibilityChangedEventArgs";
    static constexpr Guid kIids[] = {{0xBF9918EA, 0xD801, 0x4564, {0xA4, 0x95, 0xB1, 0xE8, 0x4F, 0x8A, 0xD0, 0x85}}, kIidWindowArguments};
    explicit Visibility(bool visible) : visible_(visible) {
        Interface<IVisibility>::vtable = vtable_named<Interface<IVisibility>, NUE_XONE_IINSPECTABLE(Visibility), &Visibility::get_Visible>("IVisibilityChangedEventArgs");
        Interface<IWindowArguments>::vtable = vtable_named<Interface<IWindowArguments>, NUE_XONE_IINSPECTABLE(Visibility), &Visibility::get_Handled, &Visibility::put_Handled>("ICoreWindowEventArgs");
    }
    HResult get_Visible(bool* out) { if (!out) return E_Pointer; *out = visible_; return S_Ok; }
private:
    const bool visible_;
};
class WindowArguments final : public RuntimeObject<WindowArguments, Handled> {
public:
    static constexpr const char* kName = "Windows.UI.Core.CoreWindowEventArgs";
    static constexpr Guid kIids[] = {kIidWindowArguments};
    WindowArguments() { Interface<IWindowArguments>::vtable = vtable_named<Interface<IWindowArguments>, NUE_XONE_IINSPECTABLE(WindowArguments), &WindowArguments::get_Handled, &WindowArguments::put_Handled>("ICoreWindowEventArgs"); }
};

class Launch final : public RuntimeObject<Launch, Interface<IActivated>, Interface<ILaunch>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.Activation.LaunchActivatedEventArgs";
    static constexpr Guid kIids[] = {{0xCF651713, 0xCD08, 0x4FD8, {0xB6, 0x97, 0xA2, 0x81, 0xB6, 0x54, 0x4E, 0x2E}}, {0xFBC93E26, 0xA14A, 0x4B4F, {0x82, 0xB0, 0x33, 0xBE, 0xD9, 0x20, 0xAF, 0x52}}};
    explicit Launch(std::string_view text) : text_(text) {
        Interface<IActivated>::vtable = vtable_named<Interface<IActivated>, NUE_XONE_IINSPECTABLE(Launch), &Launch::get_Kind, &Launch::get_PreviousExecutionState, &Launch::get_SplashScreen>("IActivatedEventArgs");
        Interface<ILaunch>::vtable = vtable_named<Interface<ILaunch>, NUE_XONE_IINSPECTABLE(Launch), &Launch::get_Arguments, &Launch::get_TileId>("ILaunchActivatedEventArgs");
    }
    HResult get_Kind(int32_t* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }                        // Launch
    HResult get_PreviousExecutionState(int32_t* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }     // NotRunning
    HResult get_SplashScreen(void** out) { if (!out) return E_Pointer; *out = nullptr; return S_Ok; }
    HResult get_Arguments(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view(text_)); return S_Ok; }
    HResult get_TileId(HString* out) { if (!out) return E_Pointer; *out = nullptr; return S_Ok; }
private:
    const std::string text_;
};

class Deferral final : public RuntimeObject<Deferral, Interface<IDeferral>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.SuspendingDeferral";
    static constexpr Guid kIids[] = {{0x59140509, 0x8BC9, 0x4EB4, {0xB6, 0x36, 0xDA, 0xBD, 0xC4, 0xF4, 0x6F, 0x66}}};
    explicit Deferral(std::shared_ptr<Suspension> state) : state_(std::move(state)) {
        Interface<IDeferral>::vtable = vtable_named<Interface<IDeferral>, NUE_XONE_IINSPECTABLE(Deferral), &Deferral::Complete>("ISuspendingDeferral");
        state_->begin();
    }
    ~Deferral() { Complete(); }
    HResult Complete() { if (!complete_.exchange(true)) state_->end(); return S_Ok; }
private:
    const std::shared_ptr<Suspension> state_;
    std::atomic<bool> complete_{false};
};
class Operation final : public RuntimeObject<Operation, Interface<IOperation>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.SuspendingOperation";
    static constexpr Guid kIids[] = {{0x9DA4CA41, 0x20E1, 0x4E9B, {0x9F, 0x65, 0xA9, 0xF4, 0x35, 0x34, 0x0C, 0x3A}}};
    explicit Operation(std::shared_ptr<Suspension> state) : state_(std::move(state)) { Interface<IOperation>::vtable = vtable_named<Interface<IOperation>, NUE_XONE_IINSPECTABLE(Operation), &Operation::GetDeferral, &Operation::get_Deadline>("ISuspendingOperation"); }
    HResult GetDeferral(void** out) { if (!out) return E_Pointer; *out = make<Deferral>(state_)->guest(); return S_Ok; }
    HResult get_Deadline(int64_t* out) { if (!out) return E_Pointer; *out = state_->deadline; return S_Ok; }
private:
    const std::shared_ptr<Suspension> state_;
};
class Suspending final : public RuntimeObject<Suspending, Interface<ISuspending>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.SuspendingEventArgs";
    static constexpr Guid kIids[] = {{0x96061C05, 0x2DBA, 0x4D08, {0xB0, 0xBD, 0x2B, 0x30, 0xA1, 0x31, 0xC6, 0xAA}}};
    explicit Suspending(std::shared_ptr<Suspension> state) : operation_(GuestRef::take(make<Operation>(std::move(state))->guest())) { Interface<ISuspending>::vtable = vtable_named<Interface<ISuspending>, NUE_XONE_IINSPECTABLE(Suspending), &Suspending::get_SuspendingOperation>("ISuspendingEventArgs"); }
    HResult get_SuspendingOperation(void** out) { if (!out) return E_Pointer; *out = GuestRef(operation_).detach(); return S_Ok; }
private:
    const GuestRef operation_;
};
}  // namespace

void* window_activated_arguments(int32_t state) { return make<WindowActivated>(state)->guest(); }
void* visibility_arguments(bool visible) { return make<Visibility>(visible)->guest(); }
void* window_arguments() { return make<WindowArguments>()->guest(); }
void* launch_arguments(std::string_view text) { return make<Launch>(text)->guest(); }
void* suspending_arguments(std::shared_ptr<Suspension> state) { return make<Suspending>(std::move(state))->guest(); }
}  // namespace nue::legacy::xone::app
