// Windows.Xbox.Achievements.AchievementNotifier: tells a title that the service gave an achievement. Without the service it never does.
#include "module.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::achievements {
namespace {
struct INotifierStatics; struct IAchievementSource;

class Source final : public XboxObject<Source, Interface<IAchievementSource>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Achievements.AchievementSource";
    static constexpr Guid kIids[] = {kIidNotKnown};
    Source() { Interface<IAchievementSource>::vtable = vtable_partial<Interface<IAchievementSource>, 12, NUE_XONE_IINSPECTABLE(Source), &Source::add_Unlocked, &Source::remove_Unlocked>("IAchievementSource"); }
    HResult add_Unlocked(void* handler, int64_t* token) { return unlocked_.add(handler, token); }
    HResult remove_Unlocked(int64_t token) { return unlocked_.remove(token); }
private:
    EventList unlocked_;
};

class Notifier final : public XboxObject<Notifier, Interface<INotifierStatics>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Achievements.AchievementNotifier";
    static constexpr Guid kIids[] = {{0x82CA180B, 0x30E2, 0x4EA0, {0xA6, 0x2E, 0xB6, 0x16, 0x97, 0xA2, 0xF3, 0x34}}};
    Notifier() { Interface<INotifierStatics>::vtable = vtable_partial<Interface<INotifierStatics>, 12, NUE_XONE_IINSPECTABLE(Notifier), &Notifier::get_Source>("IAchievementNotifierStatics"); }
    HResult get_Source(void** out) { static Source* s = make<Source>(); return give(GuestRef::share(s->guest()).detach(), out); }
};
}  // namespace
void add_notifier() { add_class<Notifier>(); }
}  // namespace nue::legacy::xone::xbox::achievements
