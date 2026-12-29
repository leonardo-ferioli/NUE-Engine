// Objects as a title asks the kernel for them: by name, by handle and by pointer; directories and links; and what a driver makes itself.
#include "test_core.hpp"
#include "ob/ob.hpp"

using namespace core_test;
using ob::kStatusNoMoreEntries;
using ob::ObjectTypeBody;

constexpr uint32_t kDos = 0xFFFFFFFD, kNamed = 0xFFFFFFFC;

struct Names : Running {
    uint32_t out = memory(4), next = memory(4), returned = memory(4), buffer = memory(256);
    uint32_t attributes(std::string_view name, uint32_t root = 0, uint32_t flags = 0x40) {
        const uint32_t at = memory(sizeof(ObjectAttributes));
        *k.ptr<ObjectAttributes>(at) = {root, ansi(name), flags};
        return at;
    }
    NtStatus ask(std::string_view name, std::initializer_list<uint32_t> arguments) { return NtStatus(call(name, arguments)); }
    uint32_t event(std::string_view name, uint32_t root = kNamed) {
        CHECK_EQ(ask("NtCreateEvent", {out, attributes(name, root), 0, 0}), kStatusSuccess);
        return word(out);
    }
    void close(uint32_t handle) { CHECK_EQ(ask("NtClose", {handle}), kStatusSuccess); }
    NtStatus list(uint32_t directory, uint32_t bytes = 256, bool restart = false) { return ask("NtQueryDirectoryObject", {directory, buffer, bytes, restart ? 1u : 0u, next, returned}); }
    std::string all(uint32_t directory) {
        std::string names;
        for (NtStatus status = list(directory, 256, true); status == kStatusSuccess; status = list(directory)) names += std::string(k.text(buffer)) + ' ';
        return names;
    }
    int32_t references(uint32_t body) { return int32_t(word(body - 16)); }          // OBJECT_HEADER.PointerCount
};

TEST_CASE(directories) {
    Names n;
    CHECK_EQ(n.ask("NtCreateDirectoryObject", {n.out, n.attributes("\\Own")}), kStatusSuccess);
    const uint32_t own = n.word(n.out);
    CHECK_EQ(n.ask("NtCreateDirectoryObject", {n.out, n.attributes("\\own")}), kStatusObjectNameCollision);
    CHECK_EQ(n.word(n.out), 0u);
    CHECK_EQ(n.ask("NtCreateDirectoryObject", {n.out, n.attributes("\\Nowhere\\Own")}), kStatusObjectPathNotFound);
    CHECK_EQ(n.ask("NtCreateDirectoryObject", {n.out, n.attributes("Own")}), kStatusObjectNameInvalid);                 // neither a '\' nor a root
    CHECK_EQ(n.ask("NtCreateDirectoryObject", {n.out, n.attributes("\\Two\\\\Own")}), kStatusObjectPathNotFound);
    CHECK_EQ(n.list(own), kStatusNoMoreEntries);
    n.event("Beta", own);
    n.event("alpha", own);
    CHECK_EQ(n.ask("NtCreateDirectoryObject", {n.out, n.attributes("Deeper", own)}), kStatusSuccess);
    n.event("Inside", n.word(n.out));

    // In order, each with its type; not what is in the directories below.
    CHECK_EQ(n.list(own, 256, true), kStatusSuccess);
    CHECK(n.k.text(n.buffer) == "alpha" && n.word(n.buffer + 8) == n.variable("ExEventObjectType") && n.word(n.next) == 1 && n.word(n.returned) == 12 + 5 + 1);
    CHECK_EQ(n.byte(n.k.ptr<AnsiString>(n.buffer)->Buffer + 5), 0);
    CHECK_EQ(n.list(own, 12), kStatusBufferTooSmall);
    CHECK_EQ(n.word(n.returned), 12u + 4 + 1);
    CHECK(n.all(own) == "alpha Beta Deeper ");
    CHECK_EQ(n.list(own), kStatusNoMoreEntries);
    CHECK_EQ(n.list(0x7770), kStatusInvalidHandle);

    // What a console has before its title runs.
    CHECK_EQ(n.ask("NtOpenDirectoryObject", {n.out, n.attributes("\\")}), kStatusSuccess);
    CHECK(n.all(n.word(n.out)) == "?? Device Own Win32NamedObjects ");
    const uint32_t nameless = n.memory(sizeof(ObjectAttributes));
    *n.k.ptr<ObjectAttributes>(nameless) = {kDos, 0, 0x40};
    CHECK_EQ(n.ask("NtOpenDirectoryObject", {n.out, nameless}), kStatusSuccess);
    CHECK(n.all(n.word(n.out)) == "CdRom0: D: ");
    CHECK_EQ(n.ask("NtOpenDirectoryObject", {n.out, n.attributes("\\Device")}), kStatusSuccess);
    CHECK(n.all(n.word(n.out)) == "CdRom0 Harddisk0 ");

    CHECK_EQ(n.ask("NtOpenDirectoryObject", {n.out, n.attributes("\\Own\\Beta")}), kStatusObjectTypeMismatch);
    CHECK_EQ(n.ask("NtOpenDirectoryObject", {n.out, n.attributes("\\Own\\Gamma")}), kStatusObjectNameNotFound);
    CHECK_EQ(n.ask("NtOpenDirectoryObject", {n.out, 0}), kStatusInvalidParameter);

    // The last handle takes the name along, and with it the way to what is inside.
    n.close(own);
    CHECK_EQ(n.ask("NtOpenDirectoryObject", {n.out, n.attributes("\\Own")}), kStatusObjectNameNotFound);
    CHECK_EQ(n.ask("ObReferenceObjectByName", {n.ansi("\\Own\\Beta"), 0, n.variable("ExEventObjectType"), 0, n.out}), kStatusObjectPathNotFound);
}

TEST_CASE(links) {
    Names n;
    const uint32_t name = n.ansi("\\??\\X:"), target = n.ansi("\\Device\\CdRom0");
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {name, target}), kStatusSuccess);        // no handle, and it stays
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {n.ansi("\\??\\x:"), target}), kStatusObjectNameCollision);
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {n.ansi("\\??\\Y:"), n.ansi("Device\\CdRom0")}), kStatusInvalidParameter);
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {n.ansi("\\??\\Y:"), n.ansi("\\Device\\Nothing")}), kStatusInvalidParameter);
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {n.ansi("\\??\\Y:"), n.ansi("")}), kStatusInvalidParameter);

    CHECK_EQ(n.ask("NtOpenSymbolicLinkObject", {n.out, n.attributes("X:", kDos)}), kStatusSuccess);
    const uint32_t link = n.word(n.out), text = n.memory(8), characters = n.memory(32);
    *n.k.ptr<AnsiString>(text) = {0, 32, characters};
    CHECK_EQ(n.ask("NtQuerySymbolicLinkObject", {link, text, n.returned}), kStatusSuccess);
    CHECK(n.k.text(text) == "\\Device\\CdRom0" && n.word(n.returned) == 14);
    *n.k.ptr<AnsiString>(text) = {0, 7, characters};
    CHECK_EQ(n.ask("NtQuerySymbolicLinkObject", {link, text, n.returned}), kStatusBufferTooSmall);
    CHECK(n.k.text(text) == "\\Device" && n.word(n.returned) == 14);
    CHECK_EQ(n.ask("NtQuerySymbolicLinkObject", {n.event("E"), text, 0}), kStatusObjectTypeMismatch);
    CHECK_EQ(n.ask("NtOpenSymbolicLinkObject", {n.out, n.attributes("\\Device\\CdRom0")}), kStatusObjectTypeMismatch);

    // By its name the device is found, not the link.
    CHECK_EQ(n.ask("ObReferenceObjectByName", {name, 0, n.variable("IoDeviceObjectType"), 0, n.out}), kStatusSuccess);
    CHECK(n.k.objects.type(n.word(n.out)) == ObjectType::Device);
    n.call("ObfDereferenceObject", {n.word(n.out)});

    // It goes when its handles have, and nobody finds it any more.
    CHECK_EQ(n.ask("IoDeleteSymbolicLink", {n.ansi("X:")}), kStatusObjectNameInvalid);
    CHECK_EQ(n.ask("IoDeleteSymbolicLink", {name}), kStatusSuccess);
    n.close(link);
    CHECK_EQ(n.ask("IoDeleteSymbolicLink", {name}), kStatusObjectNameNotFound);
    CHECK_EQ(n.ask("ObReferenceObjectByName", {name, 0, 0, 0, n.out}), kStatusObjectNameNotFound);

    // Links of links, and a circle of them: the answer comes all the same.
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {n.ansi("\\??\\A:"), n.ansi("\\Device")}), kStatusSuccess);
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {n.ansi("\\??\\B:"), n.ansi("\\??\\A:")}), kStatusSuccess);
    CHECK_EQ(n.ask("ObReferenceObjectByName", {n.ansi("\\??\\B:\\CdRom0"), 0, 0, 0, n.out}), kStatusSuccess);
    CHECK_EQ(n.ask("IoDeleteSymbolicLink", {n.ansi("\\??\\A:")}), kStatusSuccess);
    CHECK_EQ(n.ask("IoCreateSymbolicLink", {n.ansi("\\??\\A:"), n.ansi("\\??\\B:")}), kStatusSuccess);
    CHECK_EQ(n.ask("ObReferenceObjectByName", {n.ansi("\\??\\A:"), 0, 0, 0, n.out}), kStatusObjectNameNotFound);
}

TEST_CASE(references) {
    Names n;
    const uint32_t events = n.variable("ExEventObjectType"), mutants = n.variable("ExMutantObjectType");
    const uint32_t handle = n.event("Ready");
    CHECK_EQ(n.ask("ObReferenceObjectByHandle", {handle, mutants, n.out}), kStatusObjectTypeMismatch);
    CHECK_EQ(n.word(n.out), 0u);
    CHECK_EQ(n.ask("ObReferenceObjectByHandle", {0x7770, events, n.out}), kStatusInvalidHandle);
    CHECK_EQ(n.ask("ObReferenceObjectByHandle", {handle, events, n.out}), kStatusSuccess);
    const uint32_t body = n.word(n.out);
    CHECK(n.references(body) == 3 && n.word(body - 12) == 1 && n.word(body - 8) == events);       // the handle, the name and this one
    CHECK_EQ(n.ask("ObReferenceObjectByHandle", {handle, 0, n.out}), kStatusSuccess);             // of any type
    n.call("ObfDereferenceObject", {body});
    CHECK_EQ(n.ask("ObReferenceObjectByPointer", {body, events}), kStatusSuccess);
    CHECK_EQ(n.ask("ObReferenceObjectByPointer", {body, mutants}), kStatusObjectTypeMismatch);
    n.call("ObfReferenceObject", {body});
    CHECK_EQ(n.references(body), 5);
    n.call("ObfDereferenceObject", {body});
    n.call("ObfDereferenceObject", {body});
    CHECK_EQ(n.ask("ObReferenceObjectByName", {n.ansi("\\Win32NamedObjects\\READY"), 0, events, 0, n.out}), kStatusSuccess);
    CHECK_EQ(n.word(n.out), body);
    n.call("ObfDereferenceObject", {body});
    CHECK_EQ(n.ask("ObReferenceObjectByName", {n.ansi("\\Win32NamedObjects\\READY"), 0, mutants, 0, n.out}), kStatusObjectTypeMismatch);

    // More handles of it
    CHECK_EQ(n.ask("ObOpenObjectByName", {n.attributes("ready", kNamed), events, 0, n.out}), kStatusSuccess);
    const uint32_t second = n.word(n.out);
    CHECK_EQ(n.ask("ObOpenObjectByName", {n.attributes("ready", kNamed), mutants, 0, n.out}), kStatusObjectTypeMismatch);
    CHECK_EQ(n.ask("ObOpenObjectByPointer", {body, events, n.out}), kStatusSuccess);
    const uint32_t third = n.word(n.out);
    CHECK_EQ(n.ask("ObOpenObjectByPointer", {body, mutants, n.out}), kStatusObjectTypeMismatch);
    CHECK_EQ(n.ask("NtDuplicateObject", {second, n.out, 0}), kStatusSuccess);
    const uint32_t fourth = n.word(n.out);
    CHECK_EQ(n.ask("NtDuplicateObject", {second, n.out, 1}), kStatusSuccess);       // and closes the one it is made of
    const uint32_t fifth = n.word(n.out);
    CHECK_EQ(n.ask("NtClose", {second}), kStatusInvalidHandle);
    CHECK_EQ(n.ask("NtDuplicateObject", {second, n.out, 0}), kStatusInvalidHandle);
    CHECK_EQ(n.word(n.out), 0u);
    CHECK(handle != third && third != fourth && fourth != fifth && n.word(body - 12) == 4);
    CHECK_EQ(n.ask("NtSetEvent", {fifth, 0}), kStatusSuccess);
    CHECK_EQ(n.word(body + 4), 1u);
    for (const uint32_t h : {handle, third, fourth, fifth}) n.close(h);
    // No handle: no name. The pointer still holds it.
    CHECK_EQ(n.ask("ObOpenObjectByName", {n.attributes("ready", kNamed), events, 0, n.out}), kStatusObjectNameNotFound);
    CHECK(n.k.objects.type(body) == ObjectType::Event && n.references(body) == 1);
    n.call("ObfDereferenceObject", {body});
    CHECK(n.k.objects.type(body) == ObjectType::Any);
    CHECK_EQ(n.ask("NtClose", {0x7770}), kStatusInvalidHandle);
    // The pointer of something that is no object is said, not followed.
    n.call("ObfDereferenceObject", {n.buffer});
    CHECK(n.said("ObfDereferenceObject: there is no object at"));
}

// ---------------------------------------------------------------------------------------------------- objects that a driver makes
TEST_CASE(creation) {
    Names n;
    const uint32_t events = n.variable("ExEventObjectType");
    CHECK_EQ(n.ask("ObCreateObject", {events, n.attributes("\\a\\\\b"), 16, n.out}), kStatusObjectNameInvalid);
    CHECK_EQ(n.ask("ObCreateObject", {events, n.attributes(""), 16, n.out}), kStatusObjectNameInvalid);
    CHECK_EQ(n.ask("ObCreateObject", {0, 0, 16, n.out}), kStatusInvalidParameter);
    const auto make = [&] {
        CHECK_EQ(n.ask("ObCreateObject", {events, 0, 16, n.out}), kStatusSuccess);
        const uint32_t body = n.word(n.out);
        n.call("KeInitializeEvent", {body, 0, 0});
        return body;
    };
    const uint32_t first = make();
    CHECK_EQ(n.references(first), 1);
    CHECK_EQ(n.ask("ObInsertObject", {first, n.attributes("Kept", kNamed, kObjectPermanent), 1, n.out}), kStatusSuccess);
    const uint32_t handle = n.word(n.out);
    CHECK_EQ(n.references(first), 3);                                               // name, handle, and the one that was asked for
    // A second of the name: refused, or the first one in its place. Either way it is gone.
    uint32_t second = make();
    CHECK_EQ(n.ask("ObInsertObject", {second, n.attributes("kept", kNamed), 0, n.out}), kStatusObjectNameCollision);
    CHECK(n.k.objects.type(second) == ObjectType::Any && n.word(n.out) == 0);
    second = make();
    CHECK_EQ(n.ask("ObInsertObject", {second, n.attributes("kept", kNamed, kObjectOpenIf), 0, n.out}), kStatusObjectNameExists);
    CHECK(n.k.objects.type(second) == ObjectType::Any && n.word(first - 12) == 2);
    n.close(n.word(n.out));
    CHECK_EQ(n.ask("NtCreateMutant", {n.out, n.attributes("kept", kNamed, kObjectOpenIf), 0}), kStatusObjectTypeMismatch);

    // Permanent: it has its name without a handle, until it is made temporary.
    n.close(handle);
    CHECK_EQ(n.ask("ObReferenceObjectByName", {n.ansi("\\Win32NamedObjects\\Kept"), 0, events, 0, n.out}), kStatusSuccess);
    n.call("ObfDereferenceObject", {first});
    n.call("ObMakeTemporaryObject", {first});
    CHECK_EQ(n.ask("ObReferenceObjectByName", {n.ansi("\\Win32NamedObjects\\Kept"), 0, events, 0, n.out}), kStatusObjectNameNotFound);
    CHECK_EQ(n.references(first), 1);
    n.call("ObfDereferenceObject", {first});
    CHECK(n.k.objects.type(first) == ObjectType::Any);
}

static std::string t_told;
static uint32_t own_allocate(X86Context&, uint32_t bytes, uint32_t tag) {
    CHECK(bytes == 16 + 40 && tag == 0x6E776F54);
    t_told += 'a';
    return t_console->memory(bytes);
}
static void own_free(X86Context&, uint32_t header) { t_told += 'f'; t_console->k.free(header); }
static void own_close(X86Context&, uint32_t, uint32_t handles) { t_told += 'c'; t_told += char('0' + handles); }
static void own_delete(X86Context&, uint32_t body) { t_told += 'd'; CHECK_EQ(t_console->word(body + 36), 0x55u); }
TEST_CASE(a_type_of_its_own) {
    Names n;
    t_told.clear();
    const uint32_t type = n.memory(sizeof(ObjectTypeBody));
    *n.k.ptr<ObjectTypeBody>(type) = {n.routine<&own_allocate>(), n.routine<&own_free>(), n.routine<&own_close>(), n.routine<&own_delete>(), 0, 16, 0x6E776F54};      // its event is at 16
    CHECK_EQ(n.ask("ObCreateObject", {type, 0, 40, n.out}), kStatusSuccess);
    const uint32_t body = n.word(n.out);
    n.word(body + 36) = 0x55;
    n.call("KeInitializeEvent", {body + 16, 0, 1});
    CHECK_EQ(n.ask("ObInsertObject", {body, n.attributes("\\Device\\Mine"), 1, n.out}), kStatusSuccess);
    const uint32_t handle = n.word(n.out);
    CHECK_EQ(n.k.objects.waitable(body), body + 16);
    CHECK_EQ(n.ask("NtDuplicateObject", {handle, n.out, 0}), kStatusSuccess);
    const uint32_t second = n.word(n.out);
    CHECK_EQ(n.ask("ObReferenceObjectByHandle", {second, n.variable("ExEventObjectType"), n.out}), kStatusObjectTypeMismatch);
    CHECK_EQ(n.ask("ObOpenObjectByName", {n.attributes("\\device\\mine"), type, 0, n.out}), kStatusSuccess);
    n.close(n.word(n.out));
    n.close(second);
    n.close(handle);
    CHECK_STR(t_told.c_str(), "ac3c2c1");
    n.call("ObfDereferenceObject", {body});
    CHECK_STR(t_told.c_str(), "ac3c2c1df");
}

// Of ob/ and io/
TEST_CASE(all_there) {
    static constexpr uint32_t kOurs[] = {
        35, 36, 37, 59, 60, 61, 62, 63, 65, 66, 67, 68, 69, 72, 73, 74, 75, 76, 77, 78, 80, 81, 82, 83, 84, 85, 86, 87, 90, 91, 187, 188, 190, 195, 196, 197, 198, 200, 201, 202, 203, 207,
        208, 210, 211, 215, 218, 219, 220, 226, 236, 237, 239, 241, 242, 243, 244, 246, 247, 248, 250, 251, 359,
    };
    CHECK_EQ(std::size(kOurs), size_t(63));
    Console c;
    for (const uint32_t ordinal : kOurs) {
        const bool there = c.bridge.exports().provided(ordinal);
        if (!there) std::printf("  missing: %s\n", std::string(loader::find_export(ordinal)->name).c_str());
        CHECK(there);
    }
}

TEST_MAIN_BEGIN
    RUN(directories);
    RUN(links);
    RUN(references);
    RUN(creation);
    RUN(a_type_of_its_own);
    RUN(all_there);
TEST_MAIN_END
