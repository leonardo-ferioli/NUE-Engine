// The profile. Its name is SystemConfig::user_name. It is signed in on the console and in no service: what a service would have to answer (tokens, signatures) ends as
// it does on a console without a connection.
#include "system/user.hpp"
#include "nue_legacy/xone/system.hpp"

namespace nue::legacy::xone::xbox::system {
namespace {
struct IUserDisplayInfo;
class UserDisplayInfo final : public XboxObject<UserDisplayInfo, Interface<IUserDisplayInfo>> {
public:
    static constexpr const char* kName = "Windows.Xbox.System.UserDisplayInfo";
    static constexpr Guid kIids[] = {kIidNotKnown};
    UserDisplayInfo() {
        using U = UserDisplayInfo;
        Interface<IUserDisplayInfo>::vtable = vtable_partial<Interface<IUserDisplayInfo>, 24, NUE_XONE_IINSPECTABLE(U), &U::get_Name, Unseen{}, Unseen{}, &U::get_Name, Unseen{}, &U::get_Unknown>("IUserDisplayInfo");
    }
    // Two places give a name; the title shows both, one of them cut after 16 letters. They are the names for applications and for games, which of each is not known.
    HResult get_Name(HString* out) { return give_text(configuration().user_name, out); }
    HResult get_Unknown(bool* out) { return give_value(false, out); }                           // kept by the title next to the name and never seen used
};
}  // namespace

User::User() {
    Interface<IUser>::vtable = vtable_partial<Interface<IUser>, 40, NUE_XONE_IINSPECTABLE(User), Unseen{}, Unseen{}, Unseen{}, &User::get_DisplayInfo, &User::get_IsGuest, &User::get_IsSignedIn,
                                              Unseen{}, Unseen{}, Unseen{}, &User::get_XboxUserId, Unseen{}, &User::GetTokenAndSignatureAsync>("IUser");
}
HResult User::get_DisplayInfo(void** out) { return give(make<UserDisplayInfo>()->guest(), out); }
HResult User::get_IsSignedIn(bool* out) { return give_value(present(), out); }
HResult User::GetTokenAndSignatureAsync(HString, HString, HString, uint32_t, const void*, void** out) {
    return fail_later(async_operation("rc(Windows.Xbox.System.GetTokenAndSignatureResult;{4fbc0506-0503-4027-9489-8e46c81d2316})", "Windows.Xbox.System.GetTokenAndSignatureResult"), kNoConnection, out);
}

User& local_user() { static User* u = make<User>(); return *u; }
GuestRef user_reference() { return present() ? GuestRef::share(local_user().guest()) : GuestRef(); }

}  // namespace nue::legacy::xone::xbox::system
