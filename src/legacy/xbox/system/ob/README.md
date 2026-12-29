# system/ob: objects, handles and names

19 of the kernel's exports: everything about an object that does not depend on what it is. Events, threads and timers are made in [`ke/`](../ke/README.md) and
[`ps/`](../ps/README.md), files and devices in [`io/`](../io/README.md); all of them are objects of `objects.hpp`, which is what the rest of the kernel uses.

An object's body is in the title's memory, behind the 16 bytes of the kernel's `OBJECT_HEADER`, because a title may hold a pointer to it and wait on it. The names and the
handles are kept on the host.

## Implemented

| | |
|---|---|
| `NtClose` `NtDuplicateObject` | handles are multiples of 4; `DUPLICATE_CLOSE_SOURCE`; -2 is the calling thread wherever a handle is taken |
| `ObReferenceObjectByHandle` `ObReferenceObjectByName` `ObReferenceObjectByPointer` `ObfReferenceObject` `ObfDereferenceObject` | with the check of the type. The counts are in `OBJECT_HEADER`, where a title may look |
| `ObOpenObjectByName` `ObOpenObjectByPointer` | |
| `ObCreateObject` `ObInsertObject` `ObMakeTemporaryObject` | also for a type of the title's own: its `Allocate`, `Free`, `Close` and `Delete` routines are called, and a wait goes to the place its `OBJECT_TYPE` names |
| `NtCreateDirectoryObject` `NtOpenDirectoryObject` `NtQueryDirectoryObject` | one entry for each call, in alphabetical order. `\`, `\??`, `\Device` and `\Win32NamedObjects` are there from the start |
| `NtOpenSymbolicLinkObject` `NtQuerySymbolicLinkObject` `IoCreateSymbolicLink` `IoDeleteSymbolicLink` | the drive letters. A link leads to something that is there: an object, or a directory of a disk |
| names | roots -3 (`\??`), -4 (`\Win32NamedObjects`), a directory or an open directory of files; `OBJ_OPENIF`, `OBJ_PERMANENT`; a name goes with the last handle; up to 16 links on the way |

## Accepted and ignored

- The `Parse` routine of a title's own type. What stands behind such an object in a path is `C000003A`.
- The attributes, the access and the parse context of `ObReferenceObjectByName` and `ObOpenObjectByName`.
- The options of `NtDuplicateObject` besides `DUPLICATE_CLOSE_SOURCE`.

## Where it differs from the console

- **Case.** Names never differ by case alone. On the console a caller without `OBJ_CASE_INSENSITIVE` may tell them apart; the SDK always gives that flag.
- **Links** keep the path of their target, not a reference to it. A link whose target is gone leads to `C0000034`, and one whose target came again works again.
- **The end of a directory** whose last handle is closed: the objects in it lose their names. They live on by their handles.
- **A pointer that is no object** (`ObfDereferenceObject` of freed memory) is a line of the log. The console counts in whatever is there.
- **Handles** are not given out again, so a title that uses one after closing it always gets `C0000008`.
- `\Device\Harddisk0` is a directory here. On the console it is a device that nobody can open.

## Where the behaviour comes from

Prototypes and structures are nxdk's (CC0-1.0). The rules are those of the documented Windows kernel; where the console differs, nboxkrnl and Cxbx-Reloaded (GPL) and what
xbox_kernel_test_suite (GPL) asks were read, and nothing of them was copied. Taken from there without another source: the order in which `ObInsertObject` finds its errors,
and that `IoCreateSymbolicLink` looks for its target.

## Tests

All of them run in CI (`legacy-x86`) on Linux and Windows on x86-64 and on Linux on arm64. No title of the console has run on this part yet.

| `nue_test_legacy_xbox_system_...` | |
|---|---|
| `objects` | the class itself: references, handles, names, links |
| `names` | the exports: directories and listing them, links (also in a circle), references by handle, name and pointer, creation, permanent names, a type of the title's own; that the 63 exports of this folder and `io/` are there |
| `drives` | the drive letters as the SDK's start code makes them, and listing them |
