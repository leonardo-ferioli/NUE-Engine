// Windows.Xbox.Input.Controller, the class: the controllers there are, and its events when one comes, goes or changes hands.
#include "input/gamepad.hpp"
#include "kernel/kernel.hpp"
#include "module.hpp"
#include "system/user.hpp"

namespace nue::legacy::xone::xbox::input {
namespace {
struct IControllerStatics; struct IControllerEventArgs;

// Added and removed carry a controller; a change of pairing its user too.
template <int Kind> class EventArgs final : public XboxObject<EventArgs<Kind>, Interface<IControllerEventArgs>> {
public:
    static constexpr const char* kName = Kind == 0 ? "Windows.Xbox.Input.ControllerAddedEventArgs" : Kind == 1 ? "Windows.Xbox.Input.ControllerRemovedEventArgs" : "Windows.Xbox.Input.ControllerPairingChangedEventArgs";
    static constexpr Guid kIids[] = {kIidNotKnown};
    explicit EventArgs(GuestRef controller) : controller_(std::move(controller)), user_(system::user_reference()) {
        using A = EventArgs;
        if constexpr (Kind == 2) Interface<IControllerEventArgs>::vtable = vtable_partial<Interface<IControllerEventArgs>, 12, NUE_XONE_IINSPECTABLE(A), &A::get_Controller, &A::get_User>("IControllerPairingChangedEventArgs");
        else Interface<IControllerEventArgs>::vtable = vtable_partial<Interface<IControllerEventArgs>, 12, NUE_XONE_IINSPECTABLE(A), &A::get_Controller>("IControllerEventArgs");
    }
    HResult get_Controller(void** out) { return give(GuestRef(controller_).detach(), out); }
    HResult get_User(void** out) { return give(GuestRef(user_).detach(), out); }
private:
    const GuestRef controller_, user_;
};

class Controllers final : public XboxObject<Controllers, Interface<IControllerStatics>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Input.Controller";
    static constexpr Guid kIids[] = {{0x7400624F, 0x144B, 0x47FC, {0x9F, 0x3B, 0x1D, 0xCA, 0xFB, 0x48, 0x28, 0x73}}};
    enum Event { Added, Removed, PairingChanged, kEvents };
    Controllers() {
        using C = Controllers;
        Interface<IControllerStatics>::vtable = vtable_partial<Interface<IControllerStatics>, 24, NUE_XONE_IINSPECTABLE(C), &C::get_Controllers, &C::add<Added>, &C::remove<Added>,
                                                               &C::add<Removed>, &C::remove<Removed>, &C::add<PairingChanged>, &C::remove<PairingChanged>>("IControllerStatics");
    }
    HResult get_Controllers(void** out) {
        std::vector<GuestRef> all;
        for (const nue_gamepad_id id : connected_pads()) all.push_back(object_of(id));
        return give(make<VectorView<ObjectItem>>(collection("rc(Windows.Xbox.Input.IController;{00000000-0000-0000-0000-000000000001})", "Windows.Xbox.Input.IController"), std::move(all))->guest(), out);
    }
    template <int E> HResult add(void* handler, int64_t* token) { return events_[E].add(handler, token); }
    template <int E> HResult remove(int64_t token) { return events_[E].remove(token); }

    void came(X64Context& c, nue_gamepad_id id) {                                              // the list may have shown it before: the title is told once anyway
        const GuestRef pad = object_of(id);
        events_[Added].raise(c, nullptr, args<Added>(pad).get());
        if (system::present()) paired(c, pad);
    }
    void went(X64Context& c, nue_gamepad_id id) {
        GuestRef pad;
        {
            std::lock_guard lock(mutex_);
            for (auto it = entries_.begin(); it != entries_.end(); ++it) if (it->id == id) { pad = std::move(it->object); entries_.erase(it); break; }
        }
        if (pad) events_[Removed].raise(c, nullptr, args<Removed>(pad).get());
    }
    void paired(X64Context& c, const GuestRef& pad) { events_[PairingChanged].raise(c, nullptr, args<PairingChanged>(pad).get()); }
    void user_changed(X64Context& c) {
        for (const nue_gamepad_id id : connected_pads()) paired(c, object_of(id));
    }
private:
    struct Entry { nue_gamepad_id id; GuestRef object; };
    template <int Kind> static GuestRef args(const GuestRef& pad) { return GuestRef::take(make<EventArgs<Kind>>(pad)->guest()); }
    GuestRef object_of(nue_gamepad_id id) {                                                     // the same object each time
        std::lock_guard lock(mutex_);
        for (const Entry& e : entries_) if (e.id == id) return e.object;
        entries_.push_back({id, GuestRef::take(make<Gamepad>(id)->guest())});
        return entries_.back().object;
    }
    std::mutex mutex_;
    std::vector<Entry> entries_;
    EventList events_[kEvents];
};
Controllers& controllers() { static Controllers* c = make<Controllers>(); return *c; }

// What NUE tells, in order and on one thread at a time, outside NUE's own: a handler of the title may take its time.
struct Changes {
    struct Change { nue_gamepad_id id; bool came; };
    std::mutex mutex;
    std::vector<Change> waiting;
    bool busy = false;
    void note(nue_gamepad_id id, bool came) {
        std::lock_guard lock(mutex);
        waiting.push_back({id, came});
        if (!std::exchange(busy, true)) kernel::run_async([this] { tell(); });
    }
    void tell() {
        for (;;) {
            Change change;
            {
                std::lock_guard lock(mutex);
                if (waiting.empty()) { busy = false; return; }
                change = waiting.front();
                waiting.erase(waiting.begin());
            }
            if (change.came) controllers().came(current(), change.id); else controllers().went(current(), change.id);
        }
    }
};
}  // namespace

void user_changed() { controllers().user_changed(current()); }
void add_controller() {
    static Changes* changes = new Changes;
    add_runtime_class(Controllers::kName, [](X64Context&, const Guid& iid, void** out) { return controllers().QueryInterface(&iid, out); });
    watch_pads([](nue_gamepad_id id, bool came) { changes->note(id, came); });
}

}  // namespace nue::legacy::xone::xbox::input
