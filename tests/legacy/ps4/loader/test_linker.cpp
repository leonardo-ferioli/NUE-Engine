// Relocations (linker.hpp): every kind against its formula, with imports from a resolver that counts its questions; what must be refused; and a program bound to a shared object the
// way the bridge does it.
#include "nue_test.h"
#include "room.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/loader/linker.hpp"

#include <map>
#include <memory>

using namespace nue::ps4test;
using namespace nue::legacy::ps4::loader;

static std::string nid_text(const char* name) { return nue::legacy::ps4::nid_of(name).text; }

// An image read and copied, not relocated yet.
struct Loaded {
    ModuleFile m;
    std::unique_ptr<Room> room;
    std::string error;
    explicit Loaded(const WrittenImage& image, const char* path = "guest.prx") {
        CHECK(parse_module(image.file, path, m, error));
        CHECK_STR(error.c_str(), "");
        room = std::make_unique<Room>(m.extent);
        CHECK(copy_image(image.file, m, room->base()));
    }
    Placement placement(uint32_t tls_module = 0, uint64_t tls_offset = 0) const { return {room->base(), tls_module, tls_offset}; }
    uint64_t word(uint64_t rva) const { return room->read<uint64_t>(rva); }
    uint32_t half(uint64_t rva) const { return room->read<uint32_t>(rva); }
};
static bool says(const std::string& error, const char* words) {
    if (error.find(words) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", error.c_str(), words);
    return false;
}

static bool accepted(const std::string& error) {
    if (!error.empty()) std::printf("  \"%s\"\n", error.c_str());
    return error.empty();
}

constexpr uint64_t kFunction = 0x7F0012345000, kData = 0x7F0055550008;                      // where somebody else's things are; nobody goes there

TEST_CASE(formulas) {
    ImageWriter w(ImageKind::SharedObject, "guest", {.link_base = 0x40000});
    const uint64_t code = w.function("code", Bytes(32, 0x90)), variable = w.data(uint64_t(77));
    const uint32_t f = w.import_symbol("libkernel", "libkernel", "sceKernelUsleep"), d = w.import_symbol("libc", "libc", "stdout", SymbolKind::Data);
    const uint32_t t = w.import_symbol("libc", "libc", "errno_of_thread", SymbolKind::Thread);
    const uint32_t own = w.export_symbol("variable", variable, SymbolKind::Data, 8), own_code = w.export_symbol("code", code);
    w.thread_storage(Bytes(24, 1), 0x40, 16);
    const uint32_t own_thread = w.export_symbol("counter", 0x18, SymbolKind::Thread, 4);
    const auto place = [&](Rel type, uint32_t symbol, int64_t addend, uint64_t before = 0xCCCCCCCCCCCCCCCC) { const uint64_t at = w.data(before); w.relocation(type, at, symbol, addend); return at; };

    const uint64_t a1 = place(Rel::Address64, f, 0), a2 = place(Rel::Address64, d, -8), a3 = place(Rel::Address64, own, 0x10), a4 = place(Rel::Address64, own_code, 32);
    const uint64_t p1 = place(Rel::Pc32, own, 4), p2 = place(Rel::Pc32, own_code, -4);
    const uint64_t g1 = place(Rel::GlobalData, d, 0x99), g2 = place(Rel::GlobalData, own, 0x99);
    const uint64_t j1 = place(Rel::JumpSlot, f, 0), j2 = place(Rel::JumpSlot, own_code, 0), j3 = place(Rel::JumpSlot, f, 0x20);
    const uint64_t r1 = place(Rel::Relative, 0, int64_t(0x40000 + variable));
    const uint64_t m1 = place(Rel::TlsModule64, 0, 0, 0), m2 = place(Rel::TlsModule64, own_thread, 5, 0), m3 = place(Rel::TlsModule64, t, 0, 0), m4 = place(Rel::TlsModule64, t, 0, 100);
    const uint64_t o1 = place(Rel::TlsOffset64, own_thread, 2, 0), o2 = place(Rel::TlsOffset64, t, 0, 0), o3 = place(Rel::TlsOffset64, t, 1, 100);
    const uint64_t o4 = place(Rel::TlsOffset32, own_thread, -8, 0xCCCCCCCC00000000), o5 = place(Rel::TlsOffset32, t, 0, 0xCCCCCCCC00000003);
    const uint64_t t1 = place(Rel::ThreadOffset64, own_thread, 4), t2 = place(Rel::ThreadOffset64, 0, 0x20), t3 = place(Rel::ThreadOffset64, t, 0);
    const uint64_t t4 = place(Rel::ThreadOffset32, own_thread, 0), t5 = place(Rel::ThreadOffset32, t, 1);
    const uint64_t none = place(static_cast<Rel>(0), f, 9);
    const uint64_t odd = w.data_bytes(Bytes(16, 0xCC), 8) + 3;                              // a place that is not aligned
    w.relocation(Rel::Address64, odd, f);

    Loaded l(w.finish());
    std::map<std::string, int> asked;
    Resolver resolver;
    resolver.address = [&](const Symbol& s) -> uint64_t {
        ++asked[s.library + "!" + s.nid];
        CHECK(!s.defined && s.module == s.library);
        return s.nid == nid_text("sceKernelUsleep") ? kFunction : s.nid == nid_text("stdout") ? kData : 0;
    };
    resolver.tls = [&](const Symbol& s, TlsPlace& out) {
        CHECK(s.type == 6 && s.nid == nid_text("errno_of_thread") && s.library == "libc");
        out = {9, 0x30, 0x500};
        return true;
    };
    const bool good = relocate(l.m, l.placement(3, 0x1C0), resolver, l.error);
    CHECK_STR(l.error.c_str(), "");
    CHECK(good);
    if (!good) return;                                                                      // the words read below would lead nowhere
    const uint64_t base = l.room->base();
    CHECK_EQ(l.word(a1), kFunction);
    CHECK_EQ(l.word(a2), kData - 8);
    CHECK_EQ(l.word(a3), base + variable + 0x10);
    CHECK_EQ(l.word(a4), base + code + 32);
    CHECK_EQ(l.word(p1), 0xCCCCCCCC00000000 | uint32_t(variable + 4 - p1));                 // 4 bytes, the others as they were
    CHECK_EQ(l.word(p2), 0xCCCCCCCC00000000 | uint32_t(code - 4 - p2));
    CHECK_EQ(l.word(g1), kData);
    CHECK_EQ(l.word(g2), base + variable);
    CHECK_EQ(l.word(j1), kFunction);
    CHECK_EQ(l.word(j2), base + code);
    CHECK_EQ(l.word(j3), kFunction + 0x20);
    CHECK_EQ(l.word(r1), base + variable);
    CHECK_EQ(l.word(l.word(r1) - base), 77);
    CHECK_EQ(l.word(m1), 3);
    CHECK_EQ(l.word(m2), 3);
    CHECK_EQ(l.word(m3), 9);
    CHECK_EQ(l.word(m4), 109);
    CHECK_EQ(l.word(o1), 0x1A);
    CHECK_EQ(l.word(o2), 0x30);
    CHECK_EQ(l.word(o3), 100 + 0x31);
    CHECK_EQ(l.word(o4), 0xCCCCCCCC00000010);
    CHECK_EQ(l.word(o5), 0xCCCCCCCC00000033);
    CHECK_EQ(int64_t(l.word(t1)), 0x18 + 4 - 0x1C0);
    CHECK_EQ(int64_t(l.word(t2)), 0x20 - 0x1C0);
    CHECK_EQ(int64_t(l.word(t3)), 0x30 - 0x500);
    CHECK_EQ(l.word(t4), 0xCCCCCCCC00000000 | uint32_t(0x18 - 0x1C0));
    CHECK_EQ(l.word(t5), 0xCCCCCCCC00000000 | uint32_t(0x31 - 0x500));
    CHECK_EQ(l.word(none), 0xCCCCCCCCCCCCCCCC);
    CHECK_EQ(l.word(odd), kFunction);
    CHECK_EQ(l.word(odd - 3) & 0xFFFFFF, 0xCCCCCC);
    CHECK_EQ(asked.size(), 2);
    for (const auto& [name, times] : asked) CHECK_EQ(times, 1);
}

TEST_CASE(weak_symbols) {
    ImageWriter w(ImageKind::Program, "guest");
    w.function("start", {0xC3});
    const uint32_t maybe = w.import_symbol("libSceFoo", "libSceFoo", "maybe", SymbolKind::Function, Binding::Weak), there = w.import_symbol("libc", "libc", "there", SymbolKind::Function, Binding::Weak);
    const uint32_t thread = w.import_symbol("libSceFoo", "libSceFoo", "of_threads", SymbolKind::Thread, Binding::Weak);
    const uint64_t a = w.data(~0ull), b = w.data(~0ull), c = w.data(~0ull), d = w.data(uint64_t(0)), e = w.data(~0ull);
    w.relocation(Rel::GlobalData, a, maybe);
    w.relocation(Rel::Address64, b, maybe);
    w.relocation(Rel::JumpSlot, c, there);
    w.relocation(Rel::TlsModule64, d, thread);
    w.relocation(Rel::ThreadOffset64, e, thread);
    Loaded l(w.finish());
    const Resolver resolver{[](const Symbol& s) -> uint64_t { return s.library == "libc" ? kFunction : 0; }, [](const Symbol&, TlsPlace&) { return false; }};
    CHECK(relocate(l.m, l.placement(), resolver, l.error));
    CHECK(l.word(a) == 0 && l.word(b) == 0 && l.word(c) == kFunction && l.word(d) == 0 && l.word(e) == 0);
}

// One relocation, and what is said about it.
static std::string outcome(const std::function<void(ImageWriter&)>& write, const Resolver& resolver = {}, Placement placement = {}, bool with_threads = false) {
    ImageWriter w(ImageKind::Program, "guest");
    w.function("start", {0xC3});
    if (with_threads) w.thread_storage({1}, 8, 8);
    write(w);
    Loaded l(w.finish(), "eboot.bin");
    if (!placement.base) placement.base = l.room->base();
    const bool good = relocate(l.m, placement, resolver, l.error);
    CHECK(good == l.error.empty() && (good || l.error.find("eboot.bin: ") == 0));
    return l.error;
}

TEST_CASE(refused) {
    const uint64_t data = 0x8000 + 0x4000, end = data + 0x4000;                             // the rooms of WriterOptions
    const Resolver anywhere{[](const Symbol&) { return kFunction; }, {}};
    // an import that the resolver does not know, and one without a resolver
    CHECK(says(outcome([](ImageWriter& w) { w.import("libSceFoo", "libSceFoo", "gone"); }), ("nobody provides libSceFoo!" + nid_text("gone")).c_str()));
    CHECK(says(outcome([](ImageWriter& w) { w.import_thread_index("libSceFoo", "libSceFoo", "gone"); }, anywhere), ("thread-local variable libSceFoo!" + nid_text("gone")).c_str()));
    // kinds
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(Rel::Copy, data, w.import_symbol("libc", "libc", "x", SymbolKind::Data)); }, anywhere), "R_X86_64_COPY"));
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(static_cast<Rel>(37), data); }, anywhere), "type 37"));
    // places
    CHECK(accepted(outcome([&](ImageWriter& w) { w.pointer(end - 8, 0); })));
    CHECK(says(outcome([&](ImageWriter& w) { w.pointer(end - 7, 0); }), "is outside the image"));
    CHECK(says(outcome([&](ImageWriter& w) { w.pointer(end, 0); }), "is outside the image"));
    CHECK(says(outcome([&](ImageWriter& w) { w.pointer(~0ull - 3, 0); }), "is outside the image"));
    CHECK(says(outcome([&](ImageWriter& w) { w.pointer(1ull << 40, 0); }), "is outside the image"));
    CHECK(says(outcome([&](ImageWriter& w) { w.zeros(8); w.pointer(end + 0x100, 0); }), "is outside the image"));      // in the last page, behind the last segment
    CHECK(accepted(outcome([&](ImageWriter& w) { w.relocation(Rel::TlsOffset32, end - 4); }, anywhere)));
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(Rel::TlsModule64, end - 4); }, anywhere), "is outside the image"));
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(Rel::ThreadOffset32, end - 3); }, anywhere), "is outside the image"));
    // what is pointed to: the end of the image is a place that programs use, and nothing behind it
    CHECK(accepted(outcome([&](ImageWriter& w) { w.pointer(data, end); })));
    CHECK(says(outcome([&](ImageWriter& w) { w.pointer(data, end + 1); }), "points outside"));
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(Rel::Relative, data, 0, -1); }), "points outside"));
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(Rel::Address64, data, w.export_symbol("x", 0x10), -0x20); }), "points outside"));
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(Rel::Pc32, data, w.export_symbol("x", end + 16), -4); }), "points outside"));
    CHECK(accepted(outcome([&](ImageWriter& w) { w.relocation(Rel::Pc32, data, w.export_symbol("x", 0), -4); })));      // a call of the first function
    // what does not fit
    CHECK(says(outcome([&](ImageWriter& w) { w.relocation(Rel::TlsOffset32, data, 0, 1ll << 32); }), "32 bits"));
    Loaded somewhere([] { ImageWriter w(ImageKind::Program, "x"); return w.finish(); }());
    for (const int64_t distance : {(1ll << 31) - 1, 1ll << 31, -(1ll << 31), -(1ll << 31) - 1, 1ll << 40}) {
        ImageWriter w(ImageKind::Program, "guest");
        const uint64_t at = w.data(uint64_t(0));
        w.relocation(Rel::Pc32, at, w.import_symbol("libc", "libc", "x"));
        Loaded l(w.finish());
        const Resolver exactly{[&](const Symbol&) { return l.room->base() + at + uint64_t(distance); }, {}};
        const bool fits = distance == int32_t(distance);
        CHECK_EQ(relocate(l.m, l.placement(), exactly, l.error), fits);
        CHECK(fits ? l.half(at) == uint32_t(distance) : says(l.error, "32 bits"));
    }
    // the caller's part
    CHECK(says(outcome([&](ImageWriter& w) { w.thread_index(0); }, anywhere, {}, true), "thread-local storage"));
    CHECK(accepted(outcome([&](ImageWriter& w) { w.thread_index(0); }, anywhere, {0, 1, 8}, true)));
    CHECK(says(outcome([](ImageWriter&) {}, {}, {0x123456}), "cannot be at"));
    ModuleFile made_by_hand;
    made_by_hand.relocations.push_back({0, 1, 5, 0});
    made_by_hand.symbols.resize(5);
    std::string error;
    CHECK(!relocate(made_by_hand, somewhere.placement(), {}, error) && says(error, "symbol 5 of 5"));
}

TEST_CASE(fixed_program) {
    const Room place(0x20000);
    ImageWriter w(ImageKind::Fixed, "old", {.link_base = place.base()});
    const uint64_t start = w.function("start", {0xC3}), at = w.data(uint64_t(0)), slot = w.import("libc", "libc", "exit");
    w.pointer(at, start);
    const WrittenImage image = w.finish();
    ModuleFile m;
    std::string error;
    CHECK(parse_module(image.file, "old.bin", m, error));
    CHECK(m.lowest == place.base() && m.extent <= place.bytes());
    CHECK(copy_image(image.file, m, place.base()));
    const Resolver resolver{[](const Symbol&) { return kFunction; }, {}};
    CHECK(relocate(m, {place.base()}, resolver, error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(place.read<uint64_t>(slot), kFunction);
    CHECK_EQ(place.read<uint64_t>(at), place.base() + start);
    CHECK(!relocate(m, {place.base() + 0x4000}, resolver, error) && says(error, "it only works at"));
}

// A program and the shared object it needs, each bound with what the other one has.
TEST_CASE(two_images) {
    ImageWriter h(ImageKind::SharedObject, "libhelper");
    h.function("first", {0xC3});
    const uint64_t add = h.function("add", {0x48, 0x8D, 0x04, 0x37, 0xC3}), total = h.data(uint64_t(5));
    h.export_symbol("add", add, SymbolKind::Function, 5);
    h.export_symbol("total", total, SymbolKind::Data, 8, "libhelper_data");
    h.thread_storage({7, 0, 0, 0}, 8, 4);
    h.export_symbol("calls", 4, SymbolKind::Thread, 4);
    const uint64_t own_index = h.thread_index(4);
    ImageWriter p(ImageKind::Program, "eboot");
    p.function("start", {0xC3});
    const uint64_t to_add = p.import("libhelper", "libhelper", "add"), to_total = p.import("libhelper_data", "libhelper", "total", SymbolKind::Data);
    const uint64_t to_calls = p.import_thread_index("libhelper", "libhelper", "calls"), missing = p.import("libhelper", "libhelper", "subtract");
    p.thread_storage({1}, 0x10, 16);

    Loaded helper(h.finish(), "libhelper.prx"), program(p.finish(), "eboot.bin");
    const auto find = [&](const Symbol& import) -> const Symbol* {
        for (const Symbol& s : helper.m.symbols) if (s.defined && s.nid == import.nid && s.library == import.library && s.module == import.module) return &s;
        return nullptr;
    };
    const uint64_t program_block = ImageWriter::thread_distance(0x10, 16), helper_block = program_block + 8;
    std::string stub;
    Resolver resolver;
    resolver.address = [&](const Symbol& s) {
        if (const Symbol* e = find(s)) return e->value - helper.m.lowest + helper.room->base();
        stub = s.library + "!" + s.nid;
        return kFunction;
    };
    resolver.tls = [&](const Symbol& s, TlsPlace& out) { const Symbol* e = find(s); if (e) out = {2, e->value, helper_block}; return e != nullptr; };
    CHECK(relocate(program.m, program.placement(1, program_block), resolver, program.error));
    CHECK(relocate(helper.m, helper.placement(2, helper_block), resolver, helper.error));
    CHECK_EQ(program.word(to_add), helper.room->base() + add);
    CHECK_EQ(program.word(to_total), helper.room->base() + total);
    CHECK(program.word(to_calls) == 2 && program.word(to_calls + 8) == 4);
    CHECK(helper.word(own_index) == 2 && helper.word(own_index + 8) == 4);
    CHECK_EQ(program.word(missing), kFunction);
    CHECK(stub == "libhelper!" + nid_text("subtract"));
}

TEST_MAIN_BEGIN
    RUN(formulas);
    RUN(weak_symbols);
    RUN(refused);
    RUN(fixed_program);
    RUN(two_images);
TEST_MAIN_END
