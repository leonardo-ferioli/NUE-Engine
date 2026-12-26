// Who is on the console: User.Users and its events.
#include "module.hpp"
#include "system/user.hpp"

namespace nue::legacy::xone::xbox::system {
namespace {
struct IUserStatics; struct IUserEventArgs;

template <bool Added> class UserEventArgs final : public XboxObject<UserEventArgs<Added>, Interface<IUserEventArgs>> {
public:
    static constexpr const char* kName = Added ? "Windows.Xbox.System.UserAddedEventArgs" : "Windows.Xbox.System.UserRemovedEventArgs";
    static constexpr Guid kIids[] = {kIidNotKnown};
    UserEventArgs() { using U = UserEventArgs; Interface<IUserEventArgs>::vtable = vtable_partial<Interface<IUserEventArgs>, 12, NUE_XONE_IINSPECTABLE(U), &U::get_User>("IUserEventArgs"); }
    HResult get_User(void** out) { return give(GuestRef::share(local_user().guest()).detach(), out); }
};

class Users final : public XboxObject<Users, Interface<IUserStatics>> {
public:
    static constexpr const char* kName = User::kName;
    static constexpr Guid kIids[] = {{0xB4F23A93, 0x7FC6, 0x4A50, {0xB1, 0x53, 0x95, 0x00, 0x16, 0x38, 0x9E, 0x50}}};
    enum Event { UserAdded, UserRemoved, Unknown14, Unknown16, AudioDeviceAdded, AudioDeviceRemoved, kEvents };
    Users() {
        Interface<IUserStatics>::vtable = vtable_partial<Interface<IUserStatics>, 40, NUE_XONE_IINSPECTABLE(Users), Unseen{}, Unseen{}, Unseen{}, &Users::get_Users, &Users::add<UserAdded>, &Users::remove<UserAdded>,
                                                         &Users::add<UserRemoved>, &Users::remove<UserRemoved>, &Users::add<Unknown14>, &Users::remove<Unknown14>, &Users::add<Unknown16>, &Users::remove<Unknown16>,
                                                         &Users::add<AudioDeviceAdded>, &Users::remove<AudioDeviceAdded>, &Users::add<AudioDeviceRemoved>, &Users::remove<AudioDeviceRemoved>>("IUserStatics");
    }
    HResult get_Users(void** out) {
        std::vector<GuestRef> now;
        if (GuestRef u = user_reference()) now.push_back(std::move(u));
        return give(make<VectorView<ObjectItem>>(collection(User::kSignature, User::kName), std::move(now))->guest(), out);
    }
    template <int E> HResult add(void* handler, int64_t* token) { return events[E].add(handler, token); }
    template <int E> HResult remove(int64_t token) { return events[E].remove(token); }
    EventList events[kEvents];
};
Users& users() { static Users* u = make<Users>(); return *u; }
std::atomic<bool> g_present{true};
}  // namespace

bool present() { return g_present.load(std::memory_order_acquire); }
void set_present(bool now) {
    if (g_present.exchange(now, std::memory_order_acq_rel) == now) return;
    X64Context& c = current();
    if (now) users().events[Users::UserAdded].raise(c, nullptr, GuestRef::take(make<UserEventArgs<true>>()->guest()).get());
    else users().events[Users::UserRemoved].raise(c, nullptr, GuestRef::take(make<UserEventArgs<false>>()->guest()).get());
    input::user_changed();                                  // the controllers are the profile's, or nobody's
}
void add_user() {
    g_present = g_config.user_present;
    add_runtime_class(Users::kName, [](X64Context&, const Guid& iid, void** out) { return users().QueryInterface(&iid, out); });
}

}  // namespace nue::legacy::xone::xbox::system
