// The classes that need a service, a shop, another console or a sensor, on a machine that has none of them: they are there, their events take handlers, and what they are
// asked for ends in "no connection" or in nothing.
#include "title.hpp"
#include "networking/manifest.hpp"

#include "nue/storage.h"

#include <cstring>

using namespace title;

static const char kManifest[] = R"(<?xml version="1.0"?>
<Package xmlns:mx="urn:example"><!-- <mx:SocketDescription Name="Commented" BoundPort="1"/> -->
  <mx:SocketDescriptions>
    <mx:SocketDescription Name="Listen" SecureIpProtocol="Udp" BoundPort="4660"><mx:AllowedUsages/></mx:SocketDescription>
    <mx:SocketDescription SecureIpProtocol = 'Tcp' Name='Call' BoundPort="Dynamic/8"/>
  </mx:SocketDescriptions>
  <mx:SecureDeviceAssociationTemplates>
    <mx:SecureDeviceAssociationTemplate Name="Friends" InitiatorSocketDescription="Call" AcceptorSocketDescription="Listen" MultiplayerSessionRequirement="None"></mx:SecureDeviceAssociationTemplate>
    <mx:SecureDeviceAssociationTemplate Name="Odd" InitiatorSocketDescription="Nowhere"/>
  </mx:SecureDeviceAssociationTemplates>
</Package>)";

static void manifest() {
    const auto all = xbox::networking::association_templates(kManifest);
    CHECK_EQ(int(all.size()), 2);
    if (all.size() == 2) {
        CHECK(same(all[0].name, "Friends") && same(all[0].acceptor.name, "Listen") && same(all[0].acceptor.protocol, "Udp") && all[0].acceptor.port == 4660);
        CHECK(same(all[0].initiator.name, "Call") && same(all[0].initiator.protocol, "Tcp") && all[0].initiator.port == 0);
        CHECK(same(all[1].initiator.name, "Nowhere") && all[1].initiator.port == 0 && all[1].acceptor.name.empty());
    }
    for (size_t n = 0; n < sizeof(kManifest); ++n) xbox::networking::association_templates({kManifest, n});       // cut anywhere: no harm
    CHECK(xbox::networking::association_templates("").empty() && xbox::networking::association_templates("<!-- <a").empty());
}

// An event that takes a handler and lets it go. The handler is never called here.
static void event(X64Context& c, void* object, unsigned add) {
    const GuestRef h = handler([](X64Context&, void*, void*) { CHECK(!"an event that cannot come"); return S_Ok; });
    int64_t token = 0;
    CHECK(method(c, object, add, h.get(), &token) == S_Ok && token != 0);
    CHECK(method(c, object, add + 1, token) == S_Ok);
}

// The party: there is none, which is an answer and not a failure, and nothing can be done to it.
static void party(X64Context& c) {
    const char16_t* const name = u"Windows.Xbox.Multiplayer.Party";
    const GuestRef first = factory(c, name, {0xE6110C4C, 0x3660, 0x4230, {0x98, 0x80, 0x20, 0x8B, 0x14, 0x9A, 0x3C, 0xA4}}), second = factory(c, name, {0x15946429, 0x17A1, 0x4FDF, {0x9D, 0x67, 0x76, 0x6E, 0xD0, 0xF4, 0xB8, 0x68}}),
                   third = factory(c, name, {0x87521843, 0x2298, 0x43C4, {0x81, 0xF1, 0xC7, 0xC5, 0x0A, 0xB7, 0x94, 0xE1}}), fourth = factory(c, name, {0x4B907F32, 0x9165, 0x4193, {0x9C, 0xCE, 0x1D, 0x5C, 0xCD, 0xDD, 0x06, 0x0E}});
    void* const nobody = nullptr;
    for (unsigned add : {16u, 18u, 20u, 22u, 24u}) event(c, first.get(), add);
    for (const GuestRef& view : {object(c, third.get(), 6, 0), object(c, fourth.get(), 10, nobody, static_cast<HString>(Text("a party")))}) {
        CHECK_EQ(finish(c, view.get()), 1);
        void* none = &none;
        CHECK(method(c, view.get(), 8, &none) == S_Ok && !none);
    }
    const auto refused = [&](const GuestRef& operation, bool list) {
        CHECK_EQ(finish(c, operation.get()), 3);
        void* none = nullptr;
        CHECK((list ? method(c, operation.get(), 8, &none) : method(c, operation.get(), 8)) == int32_t(0x800704CF) && !none);
    };
    for (unsigned place : {6u, 7u, 10u, 11u, 12u}) refused(object(c, first.get(), place, nobody, nobody), false);
    refused(object(c, first.get(), 13, nobody), true);
    refused(object(c, second.get(), 6, nobody), false);
    refused(object(c, second.get(), 8, nobody, nobody), false);
    refused(object(c, fourth.get(), 8, nobody, nobody), true);
}

int main() {
    nue_test::Engine engine;
    manifest();

    const std::string root = "temp:";
    CHECK(nue_file_save((root + "AppxManifest.xml").c_str(), kManifest, sizeof kManifest - 1) == NUE_OK);
    SystemConfig config;
    config.drives = {{'G', root, false}};
    config.current_drive = 'G';
    config.service_config_id = "00000000-0000-0000-0000-00000badcafe";
    configure(config);
    add_builtin_libraries();
    xbox::add_xbox();
    X64Context& c = current();
    const Guid activation = {0x35, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

    // secure associations, by the names of the manifest
    const GuestRef templates = factory(c, u"Windows.Xbox.Networking.SecureDeviceAssociationTemplate", {0x46745A18, 0x697A, 0x47E1, {0xBB, 0x62, 0xCC, 0x71, 0xDE, 0x0F, 0xDD, 0x8C}});
    void* none = &none;
    CHECK(method(c, templates.get(), 6, static_cast<HString>(Text("Strangers")), &none) == int32_t(0x80070490) && !none);
    const GuestRef friends = object(c, templates.get(), 6, static_cast<HString>(Text("Friends")));
    CHECK_EQ(int(value<uint16_t>(c, object(c, friends.get(), 13).get(), 8)), 4660);

    // the service's identifier, the shop, what is installed
    CHECK(same(string(c, factory(c, u"Windows.Xbox.Services.XboxLiveConfiguration", {0x00193376, 0x6A84, 0x4C67, {0x84, 0xA5, 0x3B, 0x8A, 0x8A, 0xAE, 0xA7, 0x12}}).get(), 8), config.service_config_id));
    const GuestRef shop = factory(c, u"Windows.Xbox.ApplicationModel.Store.Product", {0x76EFB705, 0xBDD4, 0x4F6A, {0x8D, 0x89, 0xA9, 0x51, 0x1D, 0x40, 0xAF, 0xE7}});
    const GuestRef privilege = object(c, shop.get(), 11, static_cast<void*>(nullptr), 254u, true, static_cast<HString>(nullptr));
    CHECK_EQ(finish(c, privilege.get()), 3);
    uint32_t result = 77;
    CHECK(method(c, privilege.get(), 8, &result) == int32_t(0x800704CF));
    const GuestRef screen = object(c, shop.get(), 6, static_cast<void*>(nullptr), static_cast<HString>(nullptr));
    CHECK_EQ(finish(c, screen.get()), 3);
    CHECK(method(c, screen.get(), 8) == int32_t(0x800704CF));
    event(c, shop.get(), 13);
    const GuestRef manager = as(c, object(c, factory(c, u"Windows.Xbox.Management.Deployment.DownloadableContentPackageManager", activation).get(), 6).get(),
                                {0x971FEAAF, 0x98F8, 0x4038, {0xB8, 0xC1, 0x3A, 0x5F, 0x1A, 0x04, 0x3B, 0x97}});
    CHECK(value<uint32_t>(c, object(c, manager.get(), 6, 0).get(), 7) == 0);
    event(c, manager.get(), 7);

    party(c);

    // achievements, the player's buttons on the side, voice
    const GuestRef notifier = factory(c, u"Windows.Xbox.Achievements.AchievementNotifier", {0x82CA180B, 0x30E2, 0x4EA0, {0xA6, 0x2E, 0xB6, 0x16, 0x97, 0xA2, 0xF3, 0x34}});
    event(c, object(c, notifier.get(), 6).get(), 6);
    const GuestRef controls = as(c, object(c, factory(c, u"Windows.Xbox.Media.GameTransportControls", activation).get(), 6).get(), {0xF5BA60D7, 0x9303, 0x44CD, {0xAC, 0x0C, 0x4E, 0x53, 0x27, 0x02, 0xCD, 0x00}});
    CHECK(!value<bool>(c, controls.get(), 13));
    CHECK(method(c, controls.get(), 14, true) == S_Ok && value<bool>(c, controls.get(), 13));
    CHECK(method(c, controls.get(), 14, false) == S_Ok && !value<bool>(c, controls.get(), 13));
    for (const int place : {16, 18, 20, 22, 24}) CHECK(method(c, controls.get(), place, true) == S_Ok);
    event(c, controls.get(), 25);
    none = &none;
    CHECK(method(c, factory(c, u"Windows.Xbox.Speech.Recognition.SpeechRecognizerFactory", {0x9D99295C, 0xECD0, 0x44E5, {0x9F, 0x3D, 0x61, 0x30, 0xAC, 0xFF, 0x3A, 0x18}}).get(), 6, uint16_t(0x0C0A), &none) == S_Ok && !none);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
