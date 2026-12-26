// Windows.Xbox.Media.GameTransportControls: the play and pause of the console's own interface (remote, voice, the player on the side). None of it is here: nothing comes.
#include "module.hpp"
#include "support/object.hpp"

#include <atomic>

namespace nue::legacy::xone::xbox::media {
namespace {
struct IActivationFactory; struct IControls; struct IControlsUsed;

class Controls final : public XboxObject<Controls, Interface<IControls>, Interface<IControlsUsed>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Media.GameTransportControls";
    static constexpr Guid kIids[] = {kIidNotKnown, {0xF5BA60D7, 0x9303, 0x44CD, {0xAC, 0x0C, 0x4E, 0x53, 0x27, 0x02, 0xCD, 0x00}}};
    Controls() {
        Interface<IControls>::vtable = vtable_partial<Interface<IControls>, 40, NUE_XONE_IINSPECTABLE(Controls)>("IGameTransportControls");
        using C = Controls;
        Interface<IControlsUsed>::vtable = vtable_partial<Interface<IControlsUsed>, 40, NUE_XONE_IINSPECTABLE(C), Unseen{}, Unseen{}, Unseen{}, Unseen{}, Unseen{}, Unseen{}, Unseen{},
                                                          &C::get_Enabled, &C::put_Enabled, Unseen{}, &C::put_Button, Unseen{}, &C::put_Button, Unseen{}, &C::put_Button, Unseen{}, &C::put_Button,
                                                          Unseen{}, &C::put_Button, &C::add_ButtonPressed, &C::remove_ButtonPressed>("IGameTransportControls2");
    }
    HResult get_Enabled(bool* out) { return give_value(enabled_.load(std::memory_order_acquire), out); }           // the title turns it on and off, and looks first how it is;
    HResult put_Enabled(bool on) { enabled_.store(on, std::memory_order_release); return S_Ok; }                    // the name is a guess
    HResult put_Button(bool) { return S_Ok; }              // five of them, whether a button is of use now; no button is ever pressed here
    HResult add_ButtonPressed(void* handler, int64_t* token) { return pressed_.add(handler, token); }
    HResult remove_ButtonPressed(int64_t token) { return pressed_.remove(token); }
private:
    std::atomic<bool> enabled_{false};
    EventList pressed_;
};
class ControlsFactory final : public XboxObject<ControlsFactory, Interface<IActivationFactory>> {
public:
    static constexpr const char* kName = Controls::kName;
    static constexpr Guid kIids[] = {kIidActivationFactory};
    ControlsFactory() { Interface<IActivationFactory>::vtable = vtable_named<Interface<IActivationFactory>, NUE_XONE_IINSPECTABLE(ControlsFactory), &ControlsFactory::ActivateInstance>("IActivationFactory"); }
    HResult ActivateInstance(void** out) { return give(make<Controls>()->guest(), out); }
};
}  // namespace
void add_transport_controls() { add_class<ControlsFactory>(); }
}  // namespace nue::legacy::xone::xbox::media
