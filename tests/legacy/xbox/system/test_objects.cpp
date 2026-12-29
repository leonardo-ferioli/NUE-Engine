// The object manager, and the kernel's printf. Called as the kernel's own parts call them, without guest code.
#include "kernel.hpp"
#include "rtl/format.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::system;

struct Bed {
    StepClock clock;
    Bridge bridge{{.clock = &clock}};
    System system{bridge};
    Kernel& k = system.kernel();
    uint32_t text(const char* s) {                                              // an AnsiString in guest memory
        const uint32_t n = uint32_t(std::strlen(s)), at = k.allocate(8 + n + 1);
        std::memcpy(k.ptr<char>(at + 8), s, n + 1);
        *k.ptr<AnsiString>(at) = {uint16_t(n), uint16_t(n + 1), at + 8};
        return at;
    }
};

TEST_CASE(handles) {
    Bed b;
    Objects& o = b.k.objects;
    std::vector<uint32_t> gone;
    o.on_delete(ObjectType::Event, [&](uint32_t body) { gone.push_back(body); });
    o.on_delete(ObjectType::Mutant, [&](uint32_t) { CHECK(false); });
    uint32_t body = o.create(ObjectType::Event, 16), handle = 0, found = 0;
    CHECK(body && body % 8 == 0);
    CHECK_EQ(*b.k.ptr<uint32_t>(body - 8), o.type_address(ObjectType::Event));  // OBJECT_HEADER.Type
    CHECK_EQ(o.insert(body, nullptr, handle), kStatusSuccess);
    CHECK_EQ(o.find(handle, ObjectType::Event, found), kStatusSuccess);
    CHECK_EQ(found, body);
    CHECK_EQ(o.find(handle, ObjectType::File, found), kStatusObjectTypeMismatch);
    CHECK_EQ(o.find(0x7777, ObjectType::Any, found), kStatusInvalidHandle);
    o.reference(body);
    CHECK_EQ(o.close(handle), kStatusSuccess);
    CHECK(gone.empty());
    CHECK_EQ(o.close(handle), kStatusInvalidHandle);
    o.dereference(body);
    CHECK_EQ(gone.size(), size_t(1));
    CHECK(o.type(body) == ObjectType::Any);
    CHECK(o.type_at(b.bridge.exports().address(22)) == ObjectType::Mutant);
    const uint32_t file = o.create(ObjectType::File, sizeof(FileObject)), device = o.create(ObjectType::Device, 0), event = o.create(ObjectType::Event, 16);
    CHECK_EQ(o.waitable(file), file + 0x3C);
    CHECK_EQ(o.waitable(device), 0u);
    CHECK_EQ(o.waitable(event), event);
}

TEST_CASE(names) {
    Bed b;
    Objects& o = b.k.objects;
    const uint32_t tape = o.create(ObjectType::Device, 0), link = o.create(ObjectType::SymbolicLink, 0, std::make_shared<SymbolicLink>(SymbolicLink{"\\Device\\Tape0\\"}));
    CHECK_EQ(o.insert_path(tape, "\\Device\\Tape0"), kStatusSuccess);
    CHECK_EQ(o.insert_path(link, "\\??\\X:"), kStatusSuccess);
    CHECK_EQ(o.insert_path(link, "\\??\\x:"), kStatusObjectNameCollision);
    uint32_t body = 0;
    std::string rest;
    CHECK_EQ(o.find_path("\\??\\x:\\Data\\Level.bin", ObjectType::Any, body, &rest), kStatusSuccess);
    CHECK_EQ(body, tape);
    CHECK_STR(rest.c_str(), "\\Data\\Level.bin");                               // one '\', although the link ends in one too
    CHECK_EQ(o.find_path("\\??\\X:", ObjectType::SymbolicLink, body), kStatusSuccess);
    CHECK_EQ(body, link);
    CHECK_EQ(o.find_path("\\??\\Y:\\x", ObjectType::Any, body, &rest), kStatusObjectPathNotFound);
    CHECK_EQ(o.find_path("\\??\\Y:", ObjectType::Any, body, &rest), kStatusObjectNameNotFound);
    const ObjectAttributes a{0xFFFFFFFD, b.text("X:"), 0x40};
    CHECK(o.full_path(a) == "\\??\\X:");
    CHECK_EQ(o.remove_path("\\??\\X:"), kStatusSuccess);
    CHECK_EQ(o.find_path("\\??\\X:", ObjectType::Any, body), kStatusObjectNameNotFound);

    // Two events of one name: the second creation opens the first
    const ObjectAttributes named{0xFFFFFFFC, b.text("Ready"), 0x80};
    uint32_t first = o.create(ObjectType::Event, 16), second = o.create(ObjectType::Event, 16), h1 = 0, h2 = 0;
    const uint32_t original = first;
    CHECK_EQ(o.insert(first, &named, h1), kStatusSuccess);
    CHECK_EQ(o.insert(second, &named, h2), kStatusObjectNameExists);
    CHECK(second == original && h1 != h2);
}

TEST_CASE(prints) {
    Bed b;
    const uint32_t words = b.k.allocate(256), text = b.k.allocate(256), name = b.k.allocate(16);
    const auto say = [&](const char* f, std::initializer_list<uint32_t> arguments) {
        std::strcpy(b.k.ptr<char>(text), f);
        uint32_t at = words;
        for (const uint32_t a : arguments) { *b.k.ptr<uint32_t>(at) = a; at += 4; }
        return format(b.k, text, nue::legacy::x86::VarArgs(b.k.memory().base(), words));
    };
    std::strcpy(b.k.ptr<char>(name), "xbox");
    CHECK(say("%d %u %05X|%-6s|%.2s%%", {uint32_t(-3), 7, 0xBEEF, name, name}) == "-3 7 0BEEF|xbox  |xb%");
    CHECK(say("%I64d %08lx %c%c %hd", {0xFFFFFFFF, 0xFFFFFFFF, 0x1234, 'o', 'k', 0x18000}) == "-1 00001234 ok -32768");
    const double half = 0.5;
    uint32_t w[2];
    std::memcpy(w, &half, 8);
    CHECK(say("%.3f %s %Z", {w[0], w[1], 0, b.text("counted")}) == "0.500 (null) counted");
    CHECK(say("%*d", {5, 42}) == "   42");
}

TEST_MAIN_BEGIN
    RUN(handles);
    RUN(names);
    RUN(prints);
TEST_MAIN_END
