// The life of an application of the Windows Runtime: a title with a view of its own, from CoreApplication.Run to its end, and what the host tells it.
// The title's side is made of the layer's own objects; they are called through the same tables as a recompiled one.
#include "nue_legacy/xone/app_model.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/system.hpp"
#include "nue_legacy/xone/winrt_async.hpp"
#include "nue_legacy/xone/winrt_collections.hpp"
#include "nue_legacy/xone/winrt_events.hpp"
#include "nue_test.h"

#include <atomic>
#include <functional>
#include <thread>

using namespace nue::legacy::xone;

namespace {
constexpr Guid kApplication{0x0AACF7A4, 0x5E1D, 0x49DF, {0x80, 0x34, 0xFB, 0x6A, 0x68, 0xBC, 0x5E, 0xD1}}, kExit{0xCF86461D, 0x261E, 0x4B72, {0x9A, 0xCD, 0x44, 0xED, 0x2A, 0xCE, 0x6A, 0x29}},
    kResources{0x9FF3799E, 0x6E83, 0x468C, {0xA5, 0xB0, 0x50, 0x1C, 0xE6, 0xBB, 0x0F, 0xA1}}, kWindow{0x79B9D5F2, 0x879E, 0x4B89, {0xB7, 0x98, 0x79, 0xE4, 0x75, 0x98, 0x03, 0x0C}},
    kLaunch{0xFBC93E26, 0xA14A, 0x4B4F, {0x82, 0xB0, 0x33, 0xBE, 0xD9, 0x20, 0xAF, 0x52}}, kActivated{0xCF651713, 0xCD08, 0x4FD8, {0xB6, 0x97, 0xA2, 0x81, 0xB6, 0x54, 0x4E, 0x2E}},
    kAsyncInfo{0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
std::string g_story;
void say(const std::string& s) { g_story += s + "; "; }

struct IHandler;
class Handler final : public Object<Handler, Interface<IHandler>> {                             // any delegate: Invoke with what it gets
public:
    static constexpr Guid kIids[] = {{1, 0, 0, {1}}};
    using Function = std::function<HResult(X64Context&, void*, void*)>;
    explicit Handler(Function f) : f_(std::move(f)) { vtable = vtable_named<Interface<IHandler>, NUE_XONE_IUNKNOWN(Handler), &Handler::Invoke>("a title's delegate"); }
    HResult Invoke(X64Context& c, void* a, void* b) { return f_(c, a, b); }
private:
    Function f_;
};
GuestRef handler(Handler::Function f) { return GuestRef::take(make<Handler>(std::move(f))->guest()); }

template <class... A> HResult method(X64Context& c, const GuestRef& object, unsigned slot, A... a) { return call_method<HResult>(c, object.get(), slot, a...); }
template <class T, class... A> T value(X64Context& c, void* object, unsigned slot, A... a) { T v{}; CHECK(call_method<HResult>(c, object, slot, a..., &v) == S_Ok); return v; }
template <class... A> GuestRef object(X64Context& c, void* from, unsigned slot, A... a) { return GuestRef::take(value<void*>(c, from, slot, a...)); }
GuestRef factory(X64Context& c, const char16_t* name, const Guid& iid) { void* f = nullptr; CHECK(get_activation_factory(c, name, iid, &f) == S_Ok); return GuestRef::take(f); }
std::string string(X64Context& c, void* object, unsigned slot) { const HString s = value<HString>(c, object, slot); const std::string t = text_of(s); drop_string(s); return t; }

struct IView; struct ISource;
class View final : public RuntimeObject<View, Interface<IView>, Interface<ISource>> {
public:
    static constexpr const char* kName = "Test.View";
    static constexpr Guid kIids[] = {{0xFAAB5CD0, 0x8924, 0x45AC, {0xAD, 0x0F, 0xA0, 0x8F, 0xAE, 0x5D, 0x03, 0x24}}, {0xCD770614, 0x65C4, 0x426C, {0x94, 0x94, 0x34, 0xFC, 0x43, 0x55, 0x48, 0x62}}};
    View() {
        Interface<IView>::vtable = vtable_named<Interface<IView>, NUE_XONE_IINSPECTABLE(View), &View::Initialize, &View::SetWindow, &View::Load, &View::Run, &View::Uninitialize>("IFrameworkView");
        Interface<ISource>::vtable = vtable_named<Interface<ISource>, NUE_XONE_IINSPECTABLE(View), &View::CreateView>("IFrameworkViewSource");
    }
    HResult CreateView(void** out) { say("create"); AddRef(); *out = guest(); return S_Ok; }
    HResult Initialize(X64Context& c, void* view) {
        say("initialize");
        view_ = GuestRef::share(view);
        const GuestRef h = handler([this](X64Context& c, void*, void* arguments) {
            void* launch = nullptr;
            CHECK(query_interface(c, arguments, kActivated, &launch) == S_Ok);
            release(c, launch);
            say("activated kind " + std::to_string(value<int32_t>(c, arguments, 6)));
            CHECK(query_interface(c, arguments, kLaunch, &launch) == S_Ok);
            const GuestRef kept = GuestRef::take(launch);
            say("launched with " + string(c, launch, 6));
            return method(c, window_, 11);                                                      // Activate
        });
        CHECK(call_method<HResult>(c, view, 7, h.get(), &token_) == S_Ok && token_ != 0);
        CHECK(value<bool>(c, view, 9) && !value<bool>(c, view, 10));
        return S_Ok;
    }
    HResult SetWindow(X64Context& c, void* window) {
        say("window");
        window_ = GuestRef::share(window);
        void* same = nullptr;
        CHECK(query_interface(c, window, kWindow, &same) == S_Ok && same == window && same == core_window());
        release(c, same);
        dispatcher_ = object(c, window, 7);
        struct { float x, y, w, h; } r{};
        CHECK(call_method<HResult>(c, window, 6, &r) == S_Ok && r.x == 0 && r.y == 0 && r.w == 1280 && r.h == 720);
        int64_t t = 0;
        const GuestRef activated = handler([](X64Context& c, void*, void* a) { say("window state " + std::to_string(value<int32_t>(c, a, 6))); return S_Ok; });
        const GuestRef visible = handler([](X64Context& c, void*, void* a) { say(value<bool>(c, a, 6) ? "visible" : "hidden"); return S_Ok; });
        const GuestRef closed = handler([](X64Context&, void*, void*) { say("closed"); return S_Ok; });
        CHECK(method(c, window_, 15, activated.get(), &t) == S_Ok && method(c, window_, 35, visible.get(), &t) == S_Ok && method(c, window_, 19, closed.get(), &t) == S_Ok);
        CHECK(method(c, window_, 23, static_cast<void*>(nullptr), &t) == E_InvalidArg);
        return S_Ok;
    }
    HResult Load(HString entry) { say("load " + text_of(entry)); return S_Ok; }
    HResult Run(X64Context& c) {
        say("run");
        CHECK(value<bool>(c, dispatcher_.get(), 6));
        CHECK(method(c, dispatcher_, 7, 3) == S_Ok);                                            // all that there is
        CHECK(value<bool>(c, window_.get(), 10));
        if (body) body(c, *this);
        return S_Ok;
    }
    HResult Uninitialize(X64Context& c) { say("uninitialize"); CHECK(method(c, view_, 8, token_) == S_Ok); view_.reset(); window_.reset(); dispatcher_.reset(); return S_Ok; }
    const GuestRef& dispatcher() const { return dispatcher_; }
    const GuestRef& window() const { return window_; }
    std::function<void(X64Context&, View&)> body;
private:
    GuestRef window_, dispatcher_, view_;
    int64_t token_ = 0;
};

// One start of the title; what happened, in order.
std::string story(X64Context& c, std::function<void(X64Context&, View&)> body) {
    g_story.clear();
    View* view = make<View>();
    view->body = std::move(body);
    const GuestRef kept = GuestRef::take(view->guest());
    const GuestRef app = factory(c, u"Windows.ApplicationModel.Core.CoreApplication", kApplication);
    CHECK(method(c, app, 13, view->Interface<ISource>::guest()) == S_Ok);
    return g_story;
}

void life(X64Context& c) {
    const GuestRef app = factory(c, u"Windows.ApplicationModel.Core.CoreApplication", kApplication), resources = factory(c, u"Windows.ApplicationModel.Core.CoreApplication", kResources);
    CHECK(string(c, app.get(), 4) == "Windows.ApplicationModel.Core.CoreApplication");
    void* v = nullptr;
    CHECK(method(c, app, 12, &v) < 0 && !v);                                                    // no view before Run
    CHECK(method(c, app, 13, static_cast<void*>(nullptr)) == E_InvalidArg);
    CHECK(!value<bool>(c, core_window(), 10));                                                  // not visible until it is activated

    const std::string s = story(c, [&](X64Context& c, View& view) {
        const GuestRef same = object(c, app.get(), 12);
        CHECK(same);
        const GuestRef w = factory(c, u"Windows.UI.Core.CoreWindow", Guid{0x4D239005, 0x3C2A, 0x41B1, {0x90, 0x22, 0x53, 0x6B, 0xB9, 0xCF, 0x93, 0xB1}});
        CHECK(object(c, w.get(), 6).get() == view.window().get());
        CHECK(value<int32_t>(c, resources.get(), 6) == 0);
        int64_t suspending = 0, resuming = 0, changed = 0;
        GuestRef deferral;
        const GuestRef on_suspend = handler([&](X64Context& c, void*, void* a) {
            const GuestRef operation = object(c, a, 6);
            say("suspending");
            deferral = object(c, operation.get(), 6);
            CHECK(value<int64_t>(c, operation.get(), 7) > 0);
            return S_Ok;
        });
        const GuestRef on_resume = handler([](X64Context&, void*, void*) { say("resuming"); return S_Ok; });
        const GuestRef on_resources = handler([&](X64Context& c, void*, void*) { say("resources " + std::to_string(value<int32_t>(c, resources.get(), 6))); return S_Ok; });
        CHECK(method(c, app, 7, on_suspend.get(), &suspending) == S_Ok && method(c, app, 9, on_resume.get(), &resuming) == S_Ok && method(c, resources, 7, on_resources.get(), &changed) == S_Ok);

        // Another thread of the program is the host. The title keeps asking for its events, and ends its deferral a little later.
        std::atomic<int> done{0};
        bool saved = false, late = true;
        std::thread host([&] {
            set_resource_availability(ResourceAvailability::Constrained);
            set_resource_availability(ResourceAvailability::Constrained);                       // nothing changes
            set_window_active(false);
            set_window_visible(false);
            saved = suspend_title(20000);
            done = 1;
            while (done != 2) std::this_thread::yield();
            late = suspend_title(1);                                                            // this time it does not finish in time
            done = 3;
        });
        while (done != 1) { CHECK(method(c, view.dispatcher(), 7, 3) == S_Ok); if (deferral) { CHECK(method(c, deferral, 6) == S_Ok); deferral.reset(); } std::this_thread::yield(); }
        CHECK(saved);
        done = 2;
        while (done != 3) std::this_thread::yield();
        host.join();
        CHECK(!late);
        say("later");
        resume_title();
        set_resource_availability(ResourceAvailability::Full);
        set_window_visible(true);
        set_window_active(true);
        CHECK(method(c, view.dispatcher(), 7, 3) == S_Ok);
        deferral.reset();
        CHECK(method(c, app, 8, suspending) == S_Ok && method(c, app, 10, resuming) == S_Ok && method(c, resources, 8, changed) == S_Ok && method(c, resources, 8, changed) == S_Ok);
        CHECK(suspend_title(1000));                                                             // on the title's own thread, with nobody to ask
        close_window();
        CHECK(method(c, view.dispatcher(), 7, 2) == S_Ok);                                      // until the window is closed
    });
    const char* expected = "create; initialize; window; load ; activated kind 0; launched with -test; run; visible; window state 0; resources 1; window state 1; hidden; suspending; later; suspending; "
                           "resuming; resources 0; visible; window state 0; closed; uninitialize; ";
    if (s != expected) std::printf("got:\n%s\nexpected:\n%s\n", s.c_str(), expected);
    CHECK(s == expected);
}

void left_for_the_window(X64Context& c) {
    const GuestRef d = object(c, core_window(), 7);
    story(c, [&](X64Context& c, View&) {
        std::string order;
        const GuestRef one = handler([&](X64Context&, void*, void*) { order += "1"; return S_Ok; }), two = handler([&](X64Context&, void*, void*) { order += "2"; return E_Fail; });
        const GuestRef idle = handler([&](X64Context& c, void* a, void*) { order += value<bool>(c, a, 6) ? "i" : "?"; return S_Ok; });
        void *a = nullptr, *b = nullptr, *e = nullptr, *x = nullptr;
        CHECK(method(c, d, 9, idle.get(), &a) == S_Ok);                                         // RunIdleAsync
        CHECK(method(c, d, 8, 0, one.get(), &b) == S_Ok);                                       // RunAsync
        CHECK(method(c, d, 8, 1, two.get(), &e) == S_Ok);
        CHECK(method(c, d, 8, 0, one.get(), &x) == S_Ok);
        const GuestRef action_idle = GuestRef::take(a), action = GuestRef::take(b), failed = GuestRef::take(e), canceled = GuestRef::take(x);
        std::string finished;
        const GuestRef completed = handler([&](X64Context&, void* who, void* status) { finished += std::to_string(int32_t(reinterpret_cast<uintptr_t>(status))) + (who == action.get() ? "a" : "f"); return S_Ok; });
        CHECK(method(c, action, 6, completed.get()) == S_Ok && method(c, action, 6, completed.get()) == int32_t(0x80000018));
        CHECK(method(c, action, 8) == E_IllegalMethodCall);
        void* info = nullptr;
        CHECK(query_interface(c, canceled.get(), kAsyncInfo, &info) == S_Ok);
        const GuestRef kept = GuestRef::take(info);
        CHECK(value<int32_t>(c, info, 7) == 0 && call_method<HResult>(c, info, 9) == S_Ok && value<int32_t>(c, info, 7) == 2 && method(c, canceled, 8) == E_Abort);
        CHECK(method(c, d, 7, 1) == S_Ok);
        CHECK(order == "2");
        CHECK(method(c, d, 7, 0) == S_Ok);
        CHECK(order == "21i");
        CHECK(method(c, failed, 8) == E_Fail && method(c, action, 8) == S_Ok);
        CHECK(method(c, failed, 6, completed.get()) == S_Ok);                                   // it had ended: at once
        CHECK(finished == "1a3f");
        HResult other = S_Ok;
        std::thread([&] { other = call_method<HResult>(current(), d.get(), 7, 3); CHECK(!value<bool>(current(), d.get(), 6)); }).join();
        CHECK(other == int32_t(0x8001010E));
    });
}

void results(X64Context& c) {
    Async* a = make<Async>(async_operation("i4", "Int32"));
    const GuestRef kept = GuestRef::take(a->guest());
    void* same = nullptr;
    CHECK(query_interface(c, a->guest(), Guid{0x968B9665, 0x06ED, 0x5774, {0x8F, 0x53, 0x8E, 0xDE, 0xAB, 0xD5, 0xF7, 0xB5}}, &same) == S_Ok && same == a->guest());       // IAsyncOperation<int>
    release(c, same);
    CHECK(string(c, a->guest(), 4) == "Windows.Foundation.IAsyncOperation`1<Int32>");
    CHECK(a->complete(c, S_Ok, [](X64Context&, void* out) { *static_cast<int32_t*>(out) = 7; return S_Ok; }) && !a->complete(c, S_Ok));
    CHECK(value<int32_t>(c, a->guest(), 8) == 7);
}

void package(X64Context& c) {
    const GuestRef current = object(c, factory(c, u"Windows.ApplicationModel.Package", Guid{0x4E534BDF, 0x2960, 0x4878, {0x97, 0xA4, 0x96, 0x24, 0xDE, 0xB7, 0x2F, 0x2D}}).get(), 6);
    const GuestRef id = object(c, current.get(), 6);
    CHECK(string(c, id.get(), 6) == "Example" && string(c, id.get(), 11) == "8wekyb3d8bbwe" && string(c, id.get(), 12) == "Example_1.2.3.4_x64__8wekyb3d8bbwe" && string(c, id.get(), 13) == "Example_8wekyb3d8bbwe");
    CHECK(value<uint64_t>(c, id.get(), 7) == 0x0004000300020001ull);
    const GuestRef transfer = object(c, factory(c, u"Windows.Xbox.Management.Deployment.PackageTransferManager", Guid{0xD6CF4CAE, 0x9EB1, 0x4CBE, {0xB4, 0x26, 0x7E, 0x75, 0xD4, 0x29, 0xF8, 0x46}}).get(), 6);
    CHECK(value<bool>(c, transfer.get(), 7, 1000u) && value<int32_t>(c, transfer.get(), 10) == 2);
}
// Who listens for the pieces of the package hears of those that are there: each listener of its own, and only while it listens.
void pieces(X64Context& c) {
    const GuestRef watchers = factory(c, u"Windows.Xbox.Management.Deployment.PackageTransferWatcher", Guid{0xA306E506, 0x12F9, 0x460A, {0xB0, 0xAE, 0x50, 0xBA, 0x32, 0x8C, 0x78, 0x6C}});
    const GuestRef current = object(c, factory(c, u"Windows.ApplicationModel.Package", Guid{0x4E534BDF, 0x2960, 0x4878, {0x97, 0xA4, 0x96, 0x24, 0xDE, 0xB7, 0x2F, 0x2D}}).get(), 6);
    const auto wait = [](const std::function<bool()>& done) { for (int i = 0; i < 10000 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); CHECK(done()); };
    const auto references = [&](const GuestRef& o) { call_method<uint32_t>(c, o.get(), 1); return call_method<uint32_t>(c, o.get(), 2); };
    const auto quiet = [&](const GuestRef& watcher) { wait([&] { return references(watcher) == 1; }); };            // the layer has let go of it: nothing else will be told
    struct Heard { std::mutex mutex; std::string text; std::string get() { std::lock_guard l(mutex); return text; } void add(uint32_t n) { std::lock_guard l(mutex); text += std::to_string(n) + " "; } };
    const std::thread::id here = std::this_thread::get_id();

    const GuestRef watcher = object(c, watchers.get(), 7, current.get());
    Heard first, second;
    int64_t a = 0, b = 0;
    const GuestRef one = handler([&](X64Context& c, void* sender, void* piece) { CHECK(sender == watcher.get() && std::this_thread::get_id() != here); first.add(value<uint32_t>(c, piece, 6)); return S_Ok; });
    const GuestRef two = handler([&](X64Context& c, void*, void* piece) { second.add(value<uint32_t>(c, piece, 6)); return E_Fail; });          // what it answers stops nothing
    CHECK(method(c, watcher, 7, one.get(), &a) == S_Ok);
    quiet(watcher);
    CHECK(first.get() == "30 10 1759 7 ");
    CHECK(method(c, watcher, 7, two.get(), &b) == S_Ok && b != a);
    quiet(watcher);
    CHECK(second.get() == "30 10 1759 7 ");
    CHECK(first.get() == "30 10 1759 7 ");                                            // the first one is not told again
    CHECK(method(c, watcher, 8, a) == S_Ok && method(c, watcher, 8, b) == S_Ok);
    CHECK(method(c, watcher, 7, static_cast<void*>(nullptr), &a) == E_InvalidArg && references(watcher) == 1);

    // Taken away in the middle, by another thread and by itself
    Heard cut;
    std::atomic<bool> inside{false}, go{false};
    const GuestRef slow = handler([&](X64Context& c, void*, void* piece) { cut.add(value<uint32_t>(c, piece, 6)); inside = true; wait([&] { return go.load(); }); return S_Ok; });
    CHECK(method(c, watcher, 7, slow.get(), &a) == S_Ok);
    wait([&] { return inside.load(); });
    CHECK(method(c, watcher, 8, a) == S_Ok);
    go = true;
    quiet(watcher);
    CHECK(cut.get() == "30 ");
    Heard once;
    std::atomic<int64_t> own{0};
    const GuestRef leaves = handler([&](X64Context& c, void* sender, void* piece) { once.add(value<uint32_t>(c, piece, 6)); wait([&] { return own != 0; }); return call_method<HResult>(c, sender, 8, own.load()); });
    CHECK(method(c, watcher, 7, leaves.get(), &a) == S_Ok);
    own = a;
    quiet(watcher);
    CHECK(once.get() == "30 ");

    // The pieces that the title names, each once, also those that the package's list does not have: the manager says that they are there. The title lets go of the watcher meanwhile
    const GuestRef named = GuestRef::take(make<VectorView<ValueItem<uint32_t>>>(collection("u4", "UInt32"), std::vector<uint32_t>{5, 1759, 5})->guest());
    Heard some;
    std::atomic<int> count{0};
    const GuestRef counts = handler([&](X64Context& c, void*, void* piece) { some.add(value<uint32_t>(c, piece, 6)); ++count; return S_Ok; });
    { const GuestRef w = object(c, watchers.get(), 6, current.get(), named.get()); CHECK(method(c, w, 7, counts.get(), &a) == S_Ok); }
    wait([&] { return references(counts) == 1; });
    CHECK(some.get() == "5 1759 ");
    void* none = &none;
    CHECK(method(c, watchers, 6, current.get(), current.get(), &none) == E_NoInterface && !none);                                      // not a collection
}
// The network of a machine without a connection: an adapter, and nothing beyond it.
void network(X64Context& c) {
    const GuestRef information = factory(c, u"Windows.Networking.Connectivity.NetworkInformation", Guid{0x5074F851, 0x950D, 0x4165, {0x9C, 0x15, 0x36, 0x56, 0x19, 0x48, 0x1E, 0xEA}});
    CHECK(!value<void*>(c, information.get(), 7));
    const GuestRef profiles = object(c, information.get(), 6);
    CHECK(value<uint32_t>(c, profiles.get(), 7) == 1);
    void* first = nullptr;
    CHECK(method(c, profiles, 6, 0, &first) == S_Ok);
    const GuestRef profile = GuestRef::take(first), adapter = object(c, first, 11);
    CHECK(value<int32_t>(c, first, 7) == 0 && value<uint32_t>(c, adapter.get(), 8) == 6 && value<Guid>(c, adapter.get(), 10) != Guid{});
}
}  // namespace

int main() {
    static bool ended = false;
    SystemConfig config;
    config.window_width = 1280; config.window_height = 720;
    config.launch_arguments = "-test";
    config.package_name = "Example"; config.package_family = "Example_8wekyb3d8bbwe";
    for (uint16_t i = 0; i < 4; ++i) config.package_version[i] = uint16_t(i + 1);
    config.installed_chunks = {30, 10, 1759, 7};
    config.on_restart = [](const std::string& arguments) { CHECK(arguments == "again"); };
    config.on_exit = [](int code) { ended = true; CHECK(code == 0); std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures()); std::fflush(stdout); std::_Exit(nue_test::failures() ? 1 : 0); };
    configure(config);
    add_builtin_libraries();
    X64Context& c = current();
    results(c);
    package(c);
    pieces(c);
    network(c);
    life(c);                                                                                    // first: it sees the window for the first time
    left_for_the_window(c);
    const GuestRef restart = factory(c, u"Windows.ApplicationModel.Core.CoreApplication", Guid{0x55C3AA69, 0x234F, 0x48A7, {0xAD, 0xBB, 0x23, 0x6B, 0x4E, 0x4F, 0x7F, 0xB0}});
    method(c, restart, 6, make_string(std::string_view("again")), static_cast<void*>(nullptr));
    CHECK(ended);
    return 1;
}
