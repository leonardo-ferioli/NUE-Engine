// How titles of the console reach the sound: ActivateAudioInterfaceAsync, the names of MediaDevice, and the methods that only the console's enumerator has.
#include "guest.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/system.hpp"
#include "nue_legacy/xone/winrt.hpp"
#include "nue_legacy/xone_audio/audio.hpp"
#include "nue_test.h"
#include "kernel/api.hpp"

using namespace nue::legacy::xone;
namespace k = nue::legacy::xone::kernel;

namespace {
constexpr Guid kHandler{0x41D949AB, 0x9862, 0x444A, {0x80, 0xF6, 0xC2, 0x61, 0x33, 0x4D, 0xA5, 0xEB}}, kClient{0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
std::atomic<int> g_handlers{0};
struct IHandler;
class Handler final : public Object<Handler, Interface<IHandler>> {        // the title's side
public:
    Handler(uint64_t event, bool agile) : event_(event), agile_(agile) { ++g_handlers; vtable = vtable_named<Interface<IHandler>, NUE_XONE_IUNKNOWN(Handler), &Handler::ActivateCompleted>("handler"); }
    ~Handler() { --g_handlers; }
    void* query(const Guid& iid) { return iid == kIidUnknown || iid == kHandler || (agile_ && iid == kIidAgileObject) ? guest() : nullptr; }
    HResult ActivateCompleted(X64Context& c, void* operation) { call_method<HResult>(c, operation, 3, &code, &client); thread = k::GetCurrentThreadId(); k::SetEvent(event_); return S_Ok; }
    HResult code = 1;
    void* client = nullptr;
    uint32_t thread = 0;
private:
    const uint64_t event_;
    const bool agile_;
};
template <class R, class... A> R call(const char* library, const char* name, A... a) { return call_guest<R>(current(), resolve_import(library, name, 0), a...); }
}  // namespace

TEST_CASE(activation) {
    X64Context& c = current();
    void* statics = nullptr;
    CHECK_EQ(get_activation_factory(c, u"Windows.Media.Devices.MediaDevice", {0xAA2D9A40, 0x909F, 0x4BBA, {0xBF, 0x8B, 0x0C, 0x0D, 0x29, 0x6F, 0x14, 0xF0}}, &statics), S_Ok);
    HString id = nullptr, none = nullptr;
    CHECK_EQ(call_method<HResult>(c, statics, 10, 0, &id), S_Ok);
    CHECK_EQ(call_method<HResult>(c, statics, 9, 0, &none), S_Ok);
    CHECK(!view(id).empty() && view(none).empty());
    release(c, statics);

    const uint64_t e = k::CreateEventExW(nullptr, nullptr, 0, 0x1F0003);
    Handler* h = make<Handler>(e, true);
    void* operation = nullptr;
    const std::u16string path(view(id));
    CHECK_EQ(call<HResult>("mmdevapi.dll", "ActivateAudioInterfaceAsync", path.c_str(), &kClient, nullptr, h->guest(), &operation), S_Ok);
    CHECK_EQ(k::WaitForSingleObject(e, 5000), 0u);
    CHECK_EQ(h->code, S_Ok);
    CHECK(h->client && h->thread != k::GetCurrentThreadId());
    HResult code = 1;
    void* same = nullptr;
    CHECK_EQ(call_method<HResult>(c, operation, 3, &code, &same), S_Ok);
    CHECK(code == S_Ok && same == h->client);
    uint32_t frames = 0;
    CHECK_EQ(call_method<HResult>(c, same, 4, &frames), int32_t(0x88890001));
    release(c, same);
    release(c, h->client);
    release(c, operation);

    CHECK_EQ(call<HResult>("mmdevapi.dll", "ActivateAudioInterfaceAsync", u"nothing", &kClient, nullptr, h->guest(), &operation), S_Ok);
    CHECK_EQ(k::WaitForSingleObject(e, 5000), 0u);
    CHECK(h->code == int32_t(0x80070002) && !h->client);
    release(c, operation);
    h->Release();
    Handler* slow = make<Handler>(e, false);
    CHECK_EQ(call<HResult>("mmdevapi.dll", "ActivateAudioInterfaceAsync", path.c_str(), &kClient, nullptr, slow->guest(), &operation), E_IllegalMethodCall);
    slow->Release();
    for (int i = 0; i < 200 && g_handlers; ++i) k::Sleep(5);
    CHECK_EQ(g_handlers.load(), 0);
    drop_string(id);
    k::CloseHandle(e);
    CHECK(call<uint64_t>("mmdevapi.dll", "SetWasapiThreadAffinityMask", uint64_t(6)) != 0);
    CHECK_EQ(call<uint64_t>("mmdevapi.dll", "SetWasapiThreadAffinityMask", uint64_t(1)), 6u);
}

TEST_CASE(console_enumerator) {
    X64Context& c = current();
    constexpr Guid kClass{0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}}, kPublic{0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}},
        kConsole{0x8B557ADC, 0x555E, 0x47A0, {0xB2, 0x23, 0x43, 0x47, 0x7E, 0x48, 0x1D, 0xAD}};
    void *e = nullptr, *more = nullptr;
    CHECK_EQ(call<HResult>("combase.dll", "CoCreateInstance", &kClass, nullptr, 23, &kPublic, &e), S_Ok);
    CHECK_EQ(query_interface(c, e, kConsole, &more), S_Ok);
    uint32_t a = 0, b = 0;
    CHECK_EQ(call_method<HResult>(c, more, 8, &a, &b), S_Ok);
    CHECK(a == 6 && b == 6);
    Handler* h = make<Handler>(0, true);
    CHECK_EQ(call_method<HResult>(c, more, 9, h->guest()), S_Ok);
    release(c, more);
    release(c, e);
    h->Release();
    CHECK_EQ(g_handlers.load(), 0);                         // the enumerator let it go
}

TEST_MAIN_BEGIN
    configure({});
    add_builtin_libraries();
    nue::legacy::xone::audio::add_audio({.channels = 6, .silent = true});
    RUN(activation);
    RUN(console_enumerator);
TEST_MAIN_END
