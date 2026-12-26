// CoreApplication: the start of a title that has a view of its own (IFrameworkView), and what happens to it afterwards.
#include "winrt/app/app.hpp"
#include "kernel/api.hpp"

#include "nue/core.h"

namespace nue::legacy::xone {
namespace app {
namespace {
struct ICoreApplication; struct IExit; struct IRestart; struct IResources; struct IKinectReservation;
struct State {
    EventList suspending, resuming, exiting, resources_changed;
    std::atomic<ResourceAvailability> resources{ResourceAvailability::Full};
    std::atomic<bool> running{false}, no_kinect_reservation{false};
};
State& state() { static auto* s = new State; return *s; }

// The last three interfaces exist only on the console. Their meaning is what titles do with them: a value that says whether the title has all its resources and the
// event of its changes; a switch; a restart with other arguments, for a user.
class Application final : public RuntimeObject<Application, Interface<ICoreApplication>, Interface<IExit>, Interface<IRestart>, Interface<IResources>, Interface<IKinectReservation>> {
public:
    static constexpr const char* kName = "Windows.ApplicationModel.Core.CoreApplication";
    static constexpr Guid kIids[] = {
        {0x0AACF7A4, 0x5E1D, 0x49DF, {0x80, 0x34, 0xFB, 0x6A, 0x68, 0xBC, 0x5E, 0xD1}}, {0xCF86461D, 0x261E, 0x4B72, {0x9A, 0xCD, 0x44, 0xED, 0x2A, 0xCE, 0x6A, 0x29}},
        {0x55C3AA69, 0x234F, 0x48A7, {0xAD, 0xBB, 0x23, 0x6B, 0x4E, 0x4F, 0x7F, 0xB0}}, {0x9FF3799E, 0x6E83, 0x468C, {0xA5, 0xB0, 0x50, 0x1C, 0xE6, 0xBB, 0x0F, 0xA1}},
        {0x42A6A529, 0x3CC6, 0x4867, {0xB5, 0xB7, 0x6D, 0x1F, 0xAF, 0x53, 0x25, 0xF9}}};
    Application() {
        using A = Application;
        Interface<ICoreApplication>::vtable = vtable_named<Interface<ICoreApplication>, NUE_XONE_IINSPECTABLE(A), &A::get_Id, &A::add<&State::suspending>, &A::remove<&State::suspending>, &A::add<&State::resuming>, &A::remove<&State::resuming>,
            &A::get_Properties, &A::GetCurrentView, &A::Run, &A::RunWithActivationFactories>("ICoreApplication");
        Interface<IExit>::vtable = vtable_named<Interface<IExit>, NUE_XONE_IINSPECTABLE(A), &A::Exit, &A::add<&State::exiting>, &A::remove<&State::exiting>>("ICoreApplicationExit");
        Interface<IRestart>::vtable = vtable_named<Interface<IRestart>, NUE_XONE_IINSPECTABLE(A), &A::Restart>("CoreApplication: restart");
        Interface<IResources>::vtable = vtable_named<Interface<IResources>, NUE_XONE_IINSPECTABLE(A), &A::get_Resources, &A::add<&State::resources_changed>, &A::remove<&State::resources_changed>>("CoreApplication: resources");
        Interface<IKinectReservation>::vtable = vtable_named<Interface<IKinectReservation>, NUE_XONE_IINSPECTABLE(A), &A::get_Switch, &A::put_Switch>("CoreApplication: switch");
    }
    template <EventList State::*Event> HResult add(void* handler, int64_t* token) { return (state().*Event).add(handler, token); }
    template <EventList State::*Event> HResult remove(int64_t token) { return (state().*Event).remove(token); }

    HResult get_Id(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view("App")); return S_Ok; }
    HResult get_Properties(void** out) { if (out) *out = nullptr; NUE_LOGW("xone", "CoreApplication.Properties is not there yet"); return E_NotImpl; }
    HResult GetCurrentView(void** out) {
        if (!out) return E_Pointer;
        *out = nullptr;
        if (!dispatcher().here()) return int32_t(0x80070490);   // ERROR_NOT_FOUND: this thread has no view
        view().AddRef();
        *out = view().guest();
        return S_Ok;
    }
    HResult Run(X64Context& c, void* source);
    HResult RunWithActivationFactories(void*) { return E_NotImpl; }
    HResult Exit(X64Context& c) { state().exiting.raise(c, nullptr, nullptr); exit_title(0); }
    HResult Restart(X64Context& c, HString arguments, void*) {
        const std::string text = text_of(arguments);
        if (configuration().on_restart) configuration().on_restart(text);
        else NUE_LOGW("xone", "the title wants to start again with \"%s\"; the program does not know how, so it ends", text.c_str());
        return Exit(c);
    }
    HResult get_Resources(int32_t* out) { if (!out) return E_Pointer; *out = int32_t(state().resources.load()); return S_Ok; }
    HResult get_Switch(bool* out) { if (!out) return E_Pointer; *out = state().no_kinect_reservation; return S_Ok; }
    HResult put_Switch(bool value) { state().no_kinect_reservation = value; return S_Ok; }
};
HResult application_factory(X64Context&, const Guid& iid, void** out) { static auto* f = make<Application>(); return f->QueryInterface(&iid, out); }

// The window's thread is the one that calls Run. (Windows makes another; a title cannot tell, because its first thread only waits.)
HResult Application::Run(X64Context& c, void* source) {
    enum : unsigned { CreateView = 6, Initialize = 6, SetWindow, Load, RunView, Uninitialize };
    if (!source) return E_InvalidArg;
    if (state().running.exchange(true)) return E_IllegalMethodCall;
    struct Running { ~Running() { state().running = false; } } running;
    dispatcher().attach();
    void* made = nullptr;
    HResult r = call_method<HResult>(c, source, CreateView, &made);
    const GuestRef title = GuestRef::take(made);
    if (r < 0 || !made) return r < 0 ? r : E_Pointer;
    if ((r = call_method<HResult>(c, made, Initialize, view().guest())) < 0) return r;
    if ((r = call_method<HResult>(c, made, SetWindow, window().guest())) < 0) return r;
    if ((r = call_method<HResult>(c, made, Load, HString(nullptr))) < 0) return r;
    { const GuestRef a = GuestRef::take(launch_arguments(configuration().launch_arguments)); view().activated.raise(c, view().guest(), a.get()); }
    r = call_method<HResult>(c, made, RunView);
    const HResult last = call_method<HResult>(c, made, Uninitialize);
    return r < 0 ? r : last;
}
}  // namespace

View& view() { static auto* v = make<View>(); return *v; }
View::View() { Interface<ICoreApplicationView>::vtable = vtable_named<Interface<ICoreApplicationView>, NUE_XONE_IINSPECTABLE(View), &View::get_CoreWindow, &View::add_Activated, &View::remove_Activated, &View::get_IsMain, &View::get_IsHosted>("ICoreApplicationView"); }
HResult View::get_CoreWindow(void** out) { if (!out) return E_Pointer; window().AddRef(); *out = window().guest(); return S_Ok; }

void add_application() { add_runtime_class("Windows.ApplicationModel.Core.CoreApplication", &application_factory); }
}  // namespace app

bool suspend_title(uint32_t milliseconds) {
    kernel::FileTime now;
    kernel::GetSystemTimeAsFileTime(&now);
    int64_t deadline;
    std::memcpy(&deadline, &now, 8);
    const auto suspension = std::make_shared<app::Suspension>(deadline + int64_t(milliseconds) * 10000);
    suspension->begin();                                        // one for the handlers themselves
    const auto tell = [suspension](X64Context& c) {
        const GuestRef a = GuestRef::take(app::suspending_arguments(suspension));
        app::state().suspending.raise(c, nullptr, a.get());
        suspension->end();
    };
    if (app::dispatcher().here()) { tell(current()); milliseconds = 0; }
    else app::dispatcher().post(tell);
    kernel::Waitable* const one[] = {&suspension->ready};
    return kernel::wait(one, 1, false, milliseconds) == 0;
}
void resume_title() { app::dispatcher().post([](X64Context& c) { app::state().resuming.raise(c, nullptr, nullptr); }); }
void set_resource_availability(ResourceAvailability now) {
    if (app::state().resources.exchange(now) != now) app::dispatcher().post([](X64Context& c) { app::state().resources_changed.raise(c, nullptr, nullptr); });
}
}  // namespace nue::legacy::xone
