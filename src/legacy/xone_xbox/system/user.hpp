// Windows.Xbox.System.User: the one local profile.
#pragma once
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::system {

struct IUser;
class User final : public XboxObject<User, Interface<IUser>> {
public:
    static constexpr const char* kName = "Windows.Xbox.System.User";
    static constexpr const char* kSignature = "rc(Windows.Xbox.System.User;{a2c2223e-2f00-44e2-897e-015bceb87717})";
    static constexpr Guid kIids[] = {{0xA2C2223E, 0x2F00, 0x44E2, {0x89, 0x7E, 0x01, 0x5B, 0xCE, 0xB8, 0x77, 0x17}}};
    User();
    HResult get_DisplayInfo(void** out);
    HResult get_IsGuest(bool* out) { return give_value(false, out); }
    HResult get_IsSignedIn(bool* out);
    HResult get_XboxUserId(HString* out) { return give_text(kXboxUserId, out); }
    HResult GetTokenAndSignatureAsync(HString method, HString url, HString headers, uint32_t size, const void* body, void** out);
    static constexpr const char* kXboxUserId = "1";         // titles read it as a number. No account of the service has one like it
};

User& local_user();                                         // lives as long as the program; `present` says whether it is on the console now
bool present();
GuestRef user_reference();                                  // null when it is not present

}  // namespace nue::legacy::xone::xbox::system
