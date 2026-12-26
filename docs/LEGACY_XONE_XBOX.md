# legacy_xone_xbox: the console's own classes of an Xbox One title

The `Windows.Xbox` classes that a title asks the Windows Runtime for: who plays, the controllers, the saves, and the services that a console without a connection does
not have. A module of its own next to `legacy_xone` (`docs/LEGACY_XONE.md`), for any title. Option `NUE_WITH_LEGACY_XONE_XBOX` (needs `NUE_WITH_LEGACY_XONE`), target
`nue::legacy_xone_xbox`.

```cpp
#include "nue_legacy/xone_xbox/xbox.hpp"

xone::configure(config);        // user_name, save_root, service_config_id, drives
xone::xbox::add_xbox();         // after nue_init and configure, before load_image
```

## The console it shows

There is one profile, local to this machine, with the name in `SystemConfig::user_name`. It is signed in **on the console** and in no service. Nothing in this module opens a
connection, and nothing says that a sign-in with Microsoft went well: tokens, privileges and the shop end in "no connection" (`0x800704CF`), as an operation that starts and
then fails. `set_user_present(false)` takes the profile away and the title hears of it.

- **Controllers** are NUE's gamepads (`nue/input.h`), all of them the profile's. Triggers, sticks and rumble are NUE's too, so a program that corrects a pad there
  corrects it for the title. A title that asks a controller whether it is a wheel is told it is not.
- **Saves** are folders under `SystemConfig::save_root`, one per container, with a file per blob and an `index`. An update is all or nothing, also when the program ends in
  the middle. The quota is `XboxConfig::save_quota`.
- **The party** is empty. The operation that asks for it ends well and gives no object, which titles read as "no party"; joining, inviting and lists end in "no
  connection". Its events can be listened to and never come.
- **No Kinect.** `Windows.Kinect.KinectSensor` is not there, and the title seen takes that failure for a console without a sensor.
- **The title's manifest** (`AppxManifest.xml` next to the program) says which secure associations have which names and ports. A name that is not there is not found.

## Inside

One folder per namespace of the console, each with its own classes; `module.cpp` is the list of all.

| Folder | Classes (`Windows.Xbox.`) |
|---|---|
| `support/` | What they share: identifiers that are not known, work that fails later |
| `system/` | `System.User` |
| `input/` | `Input.Controller`, `Gamepad`, over `source.*`, the only file that knows NUE's input |
| `storage/` | `Storage.ConnectedStorageSpace` and its containers, over `store.*`, the files on disk |
| `services/` | `Services.XboxLiveConfiguration` |
| `store/`, `deployment/` | `ApplicationModel.Store.Product`, `Management.Deployment.DownloadableContentPackageManager` |
| `networking/` | `Networking.SecureDeviceAssociationTemplate`, over `manifest.*` |
| `multiplayer/` | `Multiplayer.Party`: nobody is in a party |
| `achievements/`, `media/`, `speech/` | `Achievements.AchievementNotifier`, `Media.GameTransportControls`, `Speech.Recognition.SpeechRecognizerFactory` |

A place of a table that no title has been seen using answers `E_NOTIMPL` and writes in the log which place it was, from where, and with what. An interface that nobody
knows is written too. Those lines are what to look for when a new title stops.

## How sure each thing is

There is no public documentation of these classes. What is here comes from the compiled code of one title, from the public classes of Windows that took after them, and from
use. Four degrees:

- **Proven**: something only fits one way, such as an identifier that is a hash of others, or bits whose meaning is public.
- **Used**: the title does with the answer what the name says.
- **Likely**: it fits, and another reading would fit as well.
- **Guess**: chosen so that the title goes on.

Places count from 0, with the six of `IInspectable` first.

| What | How sure |
|---|---|
| Identifiers of `User`, `ConnectedStorageSpace`, `GetTokenAndSignatureResult` and the collections of users | Proven: the identifiers of the generic interfaces made from them are the ones in the title |
| Identifiers of the classes' static interfaces | Proven: the title asks for them by class name |
| `User`: [9] display information, [10] guest, [11] signed in, [15] identifier, [17] token and signature | Used |
| `User` static: [9] list, [10]-[13] added and removed, [18]-[21] sound devices | Used |
| `User` static [14]-[17] | Guess: two more events, which never come |
| The profile's identifier in the service, `"1"` | Guess: what a real console gives to a profile that has never been online is not known |
| `UserDisplayInfo` [6], [9] names; [11] | Used; [11] is a guess (a boolean, false) |
| `Controller` static [6]-[12]; `IController` [6]-[8] | Used |
| `IGamepad` [6] vibration, [7] reading | Used. Which of the four motors is which: likely (the public order: left, right, left trigger, right trigger) |
| Reading [8]-[21] buttons, [22]-[27] triggers and sticks | Proven: the title copies each one to the bit or field of the public XInput structure |
| Reading [7], all the buttons in one number | Not there on purpose: its bits are not known. It is written in the log |
| Pairing changed: [6] controller, [7] user | [6] used. [7] is likely, but may be the user before or the one after |
| Saves: `GetForUserAsync`, containers, updates, reads and the query | Used, and in the order of the public `Windows.Gaming.XboxLive.Storage`, which took after it |
| Error codes of the saves | Likely: those of the public `GameSaveErrorStatus` |
| `XboxLiveConfiguration` [8] primary service configuration | Used |
| `Product` [11] privilege, [13]-[14] purchased; values of the result | Used; the result's type is proven |
| `Product` [6], [7] screens of the shop | Likely. Which one shows what is not known |
| `DownloadableContentPackageManager` [6] list, [7]-[8] installed | Used. The list is empty |
| `SecureDeviceAssociationTemplate` static [6] by name | Used |
| Its [13], a socket description, and that one's [8], the port | [8] used: the title listens on it. That [13] is the accepting socket and not the calling one is likely; the title seen has the same port in both |
| The code for a template that is not in the manifest | Guess: "element not found". The title tries names in turn, so it needs a failure |
| `AchievementNotifier` static [6], and the event at [6] | Used |
| `GameTransportControls` [13], [14], [25] | Used: [13] reads what [14] writes, and the title turns it on and off by looking first. The names are guesses |
| Its [16], [18], [20], [22], [24] | Used: a boolean for each of five buttons. Which one is which is not known |
| `Party`: identifiers of its four static interfaces | Proven: the title asks for them by class name |
| `PartyView`: its identifier | Proven: the one of the operation made from it is in the title |
| `Party`: places of the operations and the five events | Used. The types of the results are proven by the handlers; the names of the operations are likely |
| That "no party" is an operation that ends well without an object | Likely: the title has a path of its own for it, and goes on |
| The type of the lists of `Party` | Its identifier is not known (the title only waits for the failure) |
| `SpeechRecognizerFactory` static [6] | Used. That a console answers with no object is a guess; the title looks for one before it uses voice |

## Tests

`ctest -R legacy_xone_xbox`: the classes used through their tables of functions, as a title does. `users`, `controllers` (NUE's null gamepads), `saves` (also with the
leftovers of an update cut in the middle) and `offline`, the ones that need what is not there (services, shop, party). No window, no network.
On ARM64: `python tests/legacy/xone/run_arm64.py --module xone_xbox <Windows build> <Android arm64 build>`.
