// Windows.Xbox.Multiplayer.Party: the players who go from game to game together. The service keeps it, so a console without a connection has none: its view is an
// empty reference, which titles take for "no party", what would change it ends in "no connection", and its events never come.
#include "module.hpp"
#include "support/object.hpp"

namespace nue::legacy::xone::xbox::multiplayer {
namespace {
struct IPartyStatics; struct IPartyStatics2; struct IPartyStatics3; struct IPartyStatics4;

HResult no_party_view(void** out) {
    if (!out) return E_Pointer;
    static const char* const kView = "Windows.Xbox.Multiplayer.PartyView";
    Async* a = make<Async>(async_operation("rc(Windows.Xbox.Multiplayer.PartyView;{b9c0121f-0236-4ff0-9af9-f28cda93f643})", kView));
    a->complete(current(), S_Ok, [](X64Context&, void* result) { *static_cast<void**>(result) = nullptr; return S_Ok; });
    *out = a->guest();
    return S_Ok;
}
AsyncKind list_of(const char* name) {
    const std::string view = "Windows.Foundation.Collections.IVectorView`1<" + std::string(name) + ">";
    return async_operation("pinterface({bbe1fa4c-b0e3-4583-baef-1f1b2e483e56};rc(" + std::string(name) + ";{00000000-0000-0000-0000-000000000001}))", view);
}

class Party final : public XboxObject<Party, Interface<IPartyStatics>, Interface<IPartyStatics2>, Interface<IPartyStatics3>, Interface<IPartyStatics4>> {
public:
    static constexpr const char* kName = "Windows.Xbox.Multiplayer.Party";
    static constexpr Guid kIids[] = {{0xE6110C4C, 0x3660, 0x4230, {0x98, 0x80, 0x20, 0x8B, 0x14, 0x9A, 0x3C, 0xA4}}, {0x15946429, 0x17A1, 0x4FDF, {0x9D, 0x67, 0x76, 0x6E, 0xD0, 0xF4, 0xB8, 0x68}},
                                     {0x87521843, 0x2298, 0x43C4, {0x81, 0xF1, 0xC7, 0xC5, 0x0A, 0xB7, 0x94, 0xE1}}, {0x4B907F32, 0x9165, 0x4193, {0x9C, 0xCE, 0x1D, 0x5C, 0xCD, 0xDD, 0x06, 0x0E}}};
    enum Event { GameSessionReady, MatchStatusChanged, PartyRosterChanged, PartyStateChanged, GamePlayersChanged, kEvents };
    Party() {
        using P = Party;
        Interface<IPartyStatics>::vtable = vtable_partial<Interface<IPartyStatics>, 32, NUE_XONE_IINSPECTABLE(P), &P::change_with, &P::change_with, Unseen{}, Unseen{}, &P::change_with, &P::change_with, &P::change_with,
                                                          &P::GetGamePlayers, Unseen{}, Unseen{}, &P::add<GameSessionReady>, &P::remove<GameSessionReady>, &P::add<MatchStatusChanged>, &P::remove<MatchStatusChanged>,
                                                          &P::add<PartyRosterChanged>, &P::remove<PartyRosterChanged>, &P::add<PartyStateChanged>, &P::remove<PartyStateChanged>, &P::add<GamePlayersChanged>,
                                                          &P::remove<GamePlayersChanged>>("IPartyStatics");
        Interface<IPartyStatics2>::vtable = vtable_partial<Interface<IPartyStatics2>, 16, NUE_XONE_IINSPECTABLE(P), &P::change, Unseen{}, &P::change_with>("IPartyStatics2");
        Interface<IPartyStatics3>::vtable = vtable_partial<Interface<IPartyStatics3>, 16, NUE_XONE_IINSPECTABLE(P), &P::GetPartyView>("IPartyStatics3");
        Interface<IPartyStatics4>::vtable = vtable_partial<Interface<IPartyStatics4>, 16, NUE_XONE_IINSPECTABLE(P), Unseen{}, Unseen{}, &P::GetAssociations, Unseen{}, &P::GetPartyViewOf>("IPartyStatics4");
    }
    HResult change(void*, void** out) { return fail_later(async_action(), kNoConnection, out); }                 // of a user
    HResult change_with(void*, void*, void** out) { return fail_later(async_action(), kNoConnection, out); }     // of a user, with a session or a list
    HResult GetGamePlayers(void*, void** out) { return fail_later(list_of("Windows.Xbox.Multiplayer.GamePlayer"), kNoConnection, out); }
    HResult GetPartyView(int32_t, void** out) { return no_party_view(out); }
    HResult GetAssociations(void*, void*, void** out) { return fail_later(list_of("Windows.Xbox.Multiplayer.UserPartyAssociation"), kNoConnection, out); }       // the parties of other players
    HResult GetPartyViewOf(void*, HString, void** out) { return no_party_view(out); }
    template <int E> HResult add(void* handler, int64_t* token) { return events_[E].add(handler, token); }
    template <int E> HResult remove(int64_t token) { return events_[E].remove(token); }
private:
    EventList events_[kEvents];
};
}  // namespace
void add_party() { add_class<Party>(); }
}  // namespace nue::legacy::xone::xbox::multiplayer
