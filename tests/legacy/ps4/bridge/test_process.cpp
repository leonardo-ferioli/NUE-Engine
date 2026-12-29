// A title of several images, from its files to its end. The files are written here, and so are their "recompiled" functions: C++ in the shape the recompiler gives them, with its
// table. One title per process, so one case tells the whole story of one; those around it are what goes wrong with files, and several threads that start one module.
#include "nue_test.h"
#include "support/guest.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iterator>
#include <mutex>
#include <thread>

using namespace nue::legacy::ps4;
namespace x64 = nue::legacy::x64;
using nue::ps4test::Binding;
using nue::ps4test::ImageKind;
using nue::ps4test::ImageWriter;
using nue::ps4test::SymbolKind;
using nue::ps4test::UnwindHeader;
using nue::ps4test::WrittenImage;
using FileBytes = nue::ps4test::Bytes;

// ---------------------------------------------------------------------------------------------------- what the recompiler would have made of a file
struct Recompiled {
    const char* name;
    std::vector<X64Entry> table;
    uint32_t count = 0;
    uint64_t image = 0;                                                 // <name>_image
    X64Module module{};
    uint64_t start = 0, stop = 0, constructor = 0;                      // RVAs of module_start, module_stop and what its init_array has
    const Module* loaded = nullptr;

    explicit Recompiled(const char* n) : name(n) {}
    uint64_t function(ImageWriter& w, const char* called, X64Function* f) {
        const uint64_t rva = w.function(called, FileBytes(16, 0x90));
        table.push_back({uint32_t(rva), f});
        return rva;
    }
    const X64Module* code() {
        std::sort(table.begin(), table.end(), [](const X64Entry& a, const X64Entry& b) { return a.rva < b.rva; });
        count = uint32_t(table.size());
        module = {table.data(), &count, &image, name};
        return &module;
    }
    std::string load(const FileBytes& file, const std::string& path, bool with_code = true) {
        std::string error;
        loaded = load_module(file.data(), file.size(), {path.c_str(), with_code ? code() : nullptr}, &error);
        CHECK(loaded ? error.empty() : !error.empty());
        return error;
    }
    template <class T> T read(uint64_t rva) const { return x64_load_plain<T>(image + rva); }
    template <class T> void write(uint64_t rva, T v) const { x64_store_plain<T>(image + rva, v); }
};
// call [rip + slot], as the recompiler writes it: the return address is in the image
static uint64_t call_slot(X64Context& c, const Recompiled& r, uint64_t slot, uint64_t a = 0, uint64_t b = 0, uint64_t d = 0, uint64_t e = 0) {
    c.r[RDI] = a; c.r[RSI] = b; c.r[RDX] = d; c.r[RCX] = e;
    const uint64_t top = c.r[RSP];
    c.r[RSP] = ((top - 128) & ~uint64_t(15));
    x64_push64(c, r.image + 0x123);
    x64_call(c, r.read<uint64_t>(slot));
    c.r[RSP] = top;
    return c.r[RAX];
}
static void back(X64Context& c, uint64_t answer) { c.r[RAX] = answer; c.r[RSP] += 8; }
static bool says(const std::string& text, const std::string& words) {
    if (text.find(words) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", text.c_str(), words.c_str());
    return false;
}

static bool good(const std::string& error) {
    if (!error.empty()) std::printf("  \"%s\"\n", error.c_str());
    return error.empty();
}
static bool wrong(const char* what) { std::printf("  %s\n", what); return false; }

static std::mutex g_notes_mutex;
static std::string g_notes;                                             // what happened, in its order
static void note(const std::string& what) { std::lock_guard lock(g_notes_mutex); g_notes += what + " "; }

// The start and the end of a module: DT_INIT(size, pointer, module_start), DT_FINI(size, pointer, module_stop).
static uint64_t g_pointer = 0;
template <Recompiled* M> void start_of(X64Context& c) {
    note(std::string(M->name) + "+");
    CHECK_EQ(c.r[RDX], M->image + M->start);
    CHECK_EQ(c.r[RSP] % 16, 8);
    g_pointer = c.r[RSI];
    back(c, c.r[RDI] == 99 ? uint32_t(-5) : 40);                        // 99: a module that does not want to
}
template <Recompiled* M> void end_of(X64Context& c) {
    const bool usual = c.r[RDX] == M->image + M->stop;
    CHECK(usual || (c.r[RDX] == 0 && c.r[RDI] == 0));
    note(std::string(M->name) + (usual ? "-" : "x"));
    back(c, 0);
}
static void never(X64Context& c) { CHECK(wrong("this function is called by the start code of the module, and by nobody else")); back(c, 0); }
template <Recompiled* M> void add_start_and_end(ImageWriter& w) {
    M->start = M->function(w, "module_start", &never);
    M->stop = M->function(w, "module_stop", &never);
    M->constructor = M->function(w, "constructor", &never);
    w.export_symbol("module_start", M->start);
    w.export_symbol("module_stop", M->stop);
    w.init(M->function(w, "init", &start_of<M>));
    w.fini(M->function(w, "fini", &end_of<M>));
    w.init_array({M->constructor});
}

// ---------------------------------------------------------------------------------------------------- files that cannot be loaded
TEST_CASE(refused) {
    std::string error;
    CHECK(!link_modules(&error) && says(error, "nothing is loaded"));
    CHECK(!start_title({}));
    CHECK(!load_module("no image at all", 15, {"/app0/no.prx", nullptr}, &error) && says(error, "/app0/no.prx"));
    CHECK(!load_module(nullptr, 0, {"/app0/no.prx", nullptr}, &error));

    static Recompiled other("libother"), small("libsmall"), empty("libempty");
    ImageWriter w(ImageKind::SharedObject, "libthis");
    w.function("first", FileBytes(64, 0x90));
    w.init(w.function("init", FileBytes(16, 0x90)));
    const WrittenImage file = w.finish();
    other.table = {{0, &never}, {0x20, &never}};
    CHECK(says(other.load(file.file, "/app0/libthis.prx"), "its start (DT_INIT), at +40, is not among them"));
    small.table = {{0x40, &never}, {uint32_t(file.extent) + 0x10, &never}};
    CHECK(says(small.load(file.file, "/app0/libthis.prx"), "of another file"));
    CHECK(says(empty.load(file.file, "/app0/libthis.prx"), "are none"));
    CHECK(other.image == 0 && small.image == 0 && !module_named("libthis.prx") && !module_by_handle(1));

    // a program that works at one address only, and something else is there
    const uint64_t taken = reserve_range(0, 0x20000, kPage, false);
    CHECK(taken != 0);
    ImageWriter fixed(ImageKind::Fixed, "eboot", {.link_base = taken});
    const FileBytes bytes = fixed.finish().file;
    CHECK(!load_module(bytes.data(), bytes.size(), {"/app0/eboot.bin", nullptr}, &error) && says(error, "it only works at"));
    release_range(taken, 0x20000);
    CHECK(!module_by_handle(0) && !module_at(taken));
}

// Its unwind data, whichever way the file names it. These modules stay: nobody needs them.
TEST_CASE(unwind_data) {
    const struct { UnwindHeader kind; const char* path; } kinds[] = {
        {UnwindHeader::Whole, "/app0/whole.prx"}, {UnwindHeader::Early, "/app0/early.prx"}, {UnwindHeader::TableOnly, "/app0/table.prx"}};
    for (const auto& k : kinds) {
        ImageWriter w(ImageKind::SharedObject, "libunwound", {.link_base = 0x40000, .unwind = k.kind});
        for (const char* name : {"a", "b", "c"}) w.function(name, FileBytes(40, 0x90));
        const WrittenImage file = w.finish();
        std::string error;
        const Module* m = load_module(file.file.data(), file.file.size(), {k.path, nullptr}, &error);
        CHECK_STR(error.c_str(), "");
        CHECK(m != nullptr);
        if (!m) continue;
        CHECK_EQ(m->eh_frame_hdr, m->base + file.eh_frame_header.rva);
        CHECK_EQ(m->eh_frame_hdr_bytes, file.eh_frame_header.memory_bytes);
        CHECK_EQ(m->eh_frame, m->base + file.eh_frame.rva);
        CHECK_EQ(m->eh_frame_bytes, file.eh_frame.memory_bytes);
        CHECK(!load_module(file.file.data(), file.file.size(), {k.path, nullptr}, &error) && says(error, "loaded already"));
    }
}

// ---------------------------------------------------------------------------------------------------- the layer's side of the title
static std::atomic<int> g_threads_ended{0};
static std::atomic<uint64_t> g_thread_value{0};
static int32_t testThread(uint64_t entry, uint64_t argument) {
    ThreadDesc d;
    d.name = "worker";
    d.entry = entry;
    d.argument = argument;
    return start_thread(d, nullptr, [](Thread&, uint64_t value) { g_thread_value = value; ++g_threads_ended; }) ? 0 : -1;
}
static int32_t testLoadStart(X64Context& c, const char* name, uint64_t arguments, uint64_t pointer, int32_t* answer) {        // what sceKernelLoadStartModule does
    const Module* m = module_named(name);
    if (!m) return -2;
    *answer = start_module(c, *m, arguments, pointer);
    return m->handle;
}
static uint64_t testSymbol(int32_t handle, const char* name) { const Module* m = module_by_handle(handle); return m ? find_symbol(*m, nid_of(name)) : 0; }
static int32_t testUnload(int32_t handle) { const Module* m = module_by_handle(handle); return m && unload_module(*m) ? 0 : -1; }
static void testExit(int32_t code) { exit_title(code); }
static uint64_t testVariable(const uint64_t* index) { return reinterpret_cast<uint64_t>(tls_address(uint32_t(index[0]), index[1])); }        // __tls_get_addr
static uint64_t layers_own() { return 2; }
static uint64_t replacement() { return 3; }
static const Export kTest[] = {NUE_PS4_EXPORT(testThread), NUE_PS4_EXPORT(testLoadStart), NUE_PS4_EXPORT(testSymbol),
                               NUE_PS4_EXPORT(testUnload), NUE_PS4_EXPORT(testExit),      NUE_PS4_EXPORT(testVariable)};
static const Export kLibc[] = {NUE_PS4_EXPORT_AS("which_libc", layers_own, Done, ""), NUE_PS4_EXPORT_AS("only_the_layer", layers_own, Done, "")};

// ---------------------------------------------------------------------------------------------------- the title's modules
static Recompiled eboot("eboot"), libc("libc"), one("libone"), ring_a("libringa"), ring_b("libringb"), late("liblate"), slow("libslow");
static struct { uint64_t limit, thread_index, part, data, count, pointer; } g_one, g_late;
static uint64_t g_ring_part = 0, g_ring_number = 0;
static struct {
    uint64_t thread, load, symbol, unload, exit, variable;                                     // imports from the layer: the places of their addresses
    uint64_t add_ten, shared, which_one, which_two, replaced, which_libc, only_the_layer, ring, missing, perhaps;
    uint64_t index_one, worker, at_exit;
} g_slots;

static void one_add_ten(X64Context& c) { back(c, c.r[RDI] + one.read<uint32_t>(g_one.limit)); }
static void one_which(X64Context& c) { back(c, 1); }
static void ring_a_which(X64Context& c) { back(c, 100); }
static void one_replaced(X64Context& c) { CHECK(wrong("the host program has replaced this function")); back(c, 0); }
static void libc_which(X64Context& c) { back(c, 1); }
static void ring_go(X64Context& c) { back(c, call_slot(c, ring_a, g_ring_part, c.r[RDI]) + 1); }
static void ring_part(X64Context& c) { back(c, c.r[RDI] * x64_load_plain<uint32_t>(ring_b.read<uint64_t>(g_ring_number))); }          // a variable of the other
static void late_next(X64Context& c) {                                  // counts in its data, through a pointer the loader wrote, and in its thread-local storage
    const uint64_t count = late.read<uint64_t>(g_late.pointer);
    auto* mine = static_cast<uint32_t*>(tls_address(late.read<uint32_t>(g_late.thread_index), late.read<uint64_t>(g_late.thread_index + 8)));
    const uint32_t n = x64_load_plain<uint32_t>(count) + 1;
    x64_store_plain<uint32_t>(count, n);
    back(c, uint64_t(++*mine) << 32 | n);
}

static std::string g_stopped;
static uint64_t g_at_exit = 0;

static void eboot_worker(X64Context& c) {                               // a thread of the title: fresh storage, and then a function nobody has
    CHECK_EQ(c.r[RDI], 7);
    CHECK_EQ(x64_load_plain<uint32_t>(c.fs_base - 24 + 4), 22);
    call_slot(c, eboot, g_slots.missing);
    CHECK(wrong("a function that nobody has came back"));
    back(c, 0);
}
static void eboot_at_exit(X64Context& c) { CHECK_EQ(c.r[RDI], 77); note("handler"); back(c, 0); }

static void check_entry_block(uint64_t block) {
    const auto word = [&](unsigned i) { return x64_load_plain<uint64_t>(block + 8 * i); };
    const auto text = [&](unsigned i) { return reinterpret_cast<const char*>(static_cast<uintptr_t>(word(i))); };
    CHECK_EQ(block % 16, 0);
    CHECK_EQ(word(0), 3);
    CHECK_STR(text(1), "/app0/eboot.bin");
    CHECK_STR(text(2), "first");
    CHECK_STR(text(3), "second one");
    CHECK(word(4) == 0 && word(5) == 0);                                // the end of argv, and no environment
    uint64_t page = 0, entry = 0, canary = 0, canary_bytes = 0;
    unsigned i = 6;
    for (; i < 60 && word(i); i += 2) {
        if (word(i) == 6) page = word(i + 1);
        if (word(i) == 9) entry = word(i + 1);
        if (word(i) == 16) canary = word(i + 1);
        if (word(i) == 17) canary_bytes = word(i + 1);
    }
    CHECK(i < 60);
    CHECK_EQ(page, 0x4000);
    CHECK_EQ(entry, eboot.loaded->entry);
    CHECK(canary_bytes == 64 && canary > block && (x64_load_plain<uint64_t>(canary) | x64_load_plain<uint64_t>(canary + 8)) != 0);
}

static void eboot_main(X64Context& c) {
    note("main");
    CHECK_EQ(c.r[RSP] % 16, 8);
    for (const unsigned r : {RCX, RDX, RBX, RBP, R8, R9, R10, R12, R13, R14, R15}) CHECK_EQ(c.r[r], 0);
    CHECK(c.mxcsr == 0x9FC0 && c.fcw == 0x037F);
    CHECK_STR(current_thread().name, "TestMain");
    CHECK_EQ(current_thread().stack_high - current_thread().stack_low, 0x40000);
    g_at_exit = c.r[RSI];
    check_entry_block(c.r[RDI]);

    // what it imports, from the title's modules and from the layer
    CHECK_EQ(call_slot(c, eboot, g_slots.add_ten, 32), 42);
    CHECK_EQ(x64_load_plain<uint32_t>(eboot.read<uint64_t>(g_slots.shared)), 1234);
    CHECK_EQ(call_slot(c, eboot, g_slots.which_one), 1);                // one name in two modules: the one that the import names
    CHECK_EQ(call_slot(c, eboot, g_slots.which_two), 100);
    CHECK_EQ(call_slot(c, eboot, g_slots.replaced), 3);
    CHECK_EQ(call_slot(c, eboot, g_slots.which_libc), 1);               // the C library of the title before the layer's,
    CHECK_EQ(call_slot(c, eboot, g_slots.only_the_layer), 2);           // which has what the title's does not
    CHECK_EQ(call_slot(c, eboot, g_slots.ring, 6), 6 * 7 + 1);
    CHECK_EQ(eboot.read<uint64_t>(g_slots.perhaps), 0);                 // a weak one that nobody has

    // thread-local variables: its own at a distance from fs that the console's linker wrote into the code, another module's through its number
    const uint64_t mine = c.fs_base - 24;
    CHECK(x64_load_plain<uint32_t>(mine) == 21 && x64_load_plain<uint32_t>(mine + 4) == 22 && x64_load_plain<uint32_t>(mine + 8) == 0);
    x64_store_plain<uint32_t>(mine + 4, 1000);
    const uint64_t theirs = call_slot(c, eboot, g_slots.variable, eboot.image + g_slots.index_one);
    CHECK_EQ(x64_load_plain<uint32_t>(theirs), 112);
    CHECK_EQ(call_slot(c, eboot, g_slots.thread, eboot.image + g_slots.worker, 7), 0);
    for (int i = 0; i < 60'000 && !g_threads_ended; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(g_threads_ended == 1 && g_thread_value == 13);
    CHECK(says(g_stopped, "libNobody!") && says(g_stopped, "is not implemented (called from eboot.bin+123)"));

    // a module it asks for by name: started once, unloaded, started again with fresh data
    const auto load = [&](const char* name, uint64_t arguments, int32_t& answer) {
        return int32_t(call_slot(c, eboot, g_slots.load, reinterpret_cast<uint64_t>(name), arguments, 0x5555, reinterpret_cast<uint64_t>(&answer)));
    };
    const auto next = [&](int32_t handle) {
        const uint64_t f = call_slot(c, eboot, g_slots.symbol, uint64_t(uint32_t(handle)), reinterpret_cast<uint64_t>("late_next"));
        CHECK_EQ(f, late.image + g_late.part);
        return call_guest<uint64_t>(c, f);
    };
    int32_t answer = 0;
    CHECK_EQ(load("/app0/plugins/nothing.prx", 4, answer), -2);
    CHECK(!late.loaded->started);
    const int32_t handle = load("/app0/plugins/liblate.prx", 4, answer);
    CHECK(handle == late.loaded->handle && answer == 40 && g_pointer == 0x5555 && late.loaded->started);
    CHECK_EQ(load("/app0/plugins/liblate.prx", 4, answer), handle);
    CHECK_EQ(answer, 40);
    CHECK(next(handle) == (uint64_t(10) << 32 | 6) && next(handle) == (uint64_t(11) << 32 | 7));
    CHECK_EQ(call_slot(c, eboot, g_slots.unload, uint64_t(uint32_t(handle))), 0);
    CHECK_EQ(int32_t(call_slot(c, eboot, g_slots.unload, uint64_t(uint32_t(handle)))), -1);
    CHECK_EQ(int32_t(call_slot(c, eboot, g_slots.unload, uint64_t(uint32_t(one.loaded->handle)))), -1);        // the program needs this one
    CHECK(!late.loaded->started);
    load("liblate", 99, answer);
    CHECK(answer == -5 && !late.loaded->started);
    CHECK_EQ(load("liblate.prx", 4, answer), handle);
    CHECK(answer == 40 && next(handle) == (uint64_t(10) << 32 | 6));

    // its end, as the C library does it: the list, with the function that came in rsi, then the kernel
    add_exit_handler(eboot.image + g_slots.at_exit, 77);
    c.r[RDI] = 0xDEAD;
    x64_push64(c, eboot.image + 0x140);
    x64_call(c, g_at_exit);
    CHECK(!one.loaded->started && !late.loaded->started);
    call_slot(c, eboot, g_slots.exit, 37);
    CHECK(wrong("the program goes on behind its end"));
    back(c, 0);
}

// ---------------------------------------------------------------------------------------------------- the title
static void load_one() {
    ImageWriter w(ImageKind::SharedObject, "libone");
    add_start_and_end<&one>(w);
    g_one.limit = w.constant(uint32_t(10));
    w.export_symbol("add_ten", one.function(w, "add_ten", &one_add_ten));
    w.export_symbol("shared", w.data(uint32_t(1234)), SymbolKind::Data, 4);
    w.export_symbol("which", one.function(w, "which", &one_which), SymbolKind::Function, 0, "libshared");
    w.export_symbol("replaced", one.function(w, "replaced", &one_replaced));
    FileBytes initial;
    for (const uint32_t v : {111u, 112u}) nue::ps4test::append(initial, v);
    w.thread_storage(initial, 0x40, 32);
    w.export_symbol("variable_of_one", 4, SymbolKind::Thread, 4);
    w.need("libringb.prx");
    CHECK(good(one.load(w.finish().file, "/app0/sce_module/libone.prx")));
}
static void load_late() {
    ImageWriter w(ImageKind::SharedObject, "liblate", {.link_base = 0x100000});
    add_start_and_end<&late>(w);
    g_late.part = late.function(w, "late_next", &late_next);
    w.export_symbol("late_next", g_late.part);
    g_late.count = w.data(uint32_t(5));
    g_late.pointer = w.data(uint64_t(0));
    w.pointer(g_late.pointer, g_late.count);
    FileBytes initial;
    nue::ps4test::append(initial, uint32_t(9));
    w.thread_storage(initial, 4, 4);
    g_late.thread_index = w.thread_index(0);
    CHECK(good(late.load(nue::ps4test::self_of(w.finish().file), "/app0/plugins/liblate.prx")));
}
static void load_ring() {                                               // two modules that need each other
    ImageWriter a(ImageKind::SharedObject, "libringa");
    add_start_and_end<&ring_a>(a);
    a.export_symbol("ring", ring_a.function(a, "ring", &ring_go));
    a.export_symbol("number", a.data(uint32_t(7)), SymbolKind::Data, 4);
    a.export_symbol("which", ring_a.function(a, "which", &ring_a_which), SymbolKind::Function, 0, "libshared");
    g_ring_part = a.import("libringb", "libringb", "part");
    CHECK(good(ring_a.load(a.finish().file, "/app0/sce_module/libringa.prx")));
    ImageWriter b(ImageKind::SharedObject, "libringb");
    add_start_and_end<&ring_b>(b);
    b.export_symbol("part", ring_b.function(b, "part", &ring_part));
    g_ring_number = b.import("libringa", "libringa", "number", SymbolKind::Data);
    CHECK(good(ring_b.load(b.finish().file, "/app0/sce_module/libringb.prx")));
}
static void load_libc() {
    ImageWriter w(ImageKind::SharedObject, "libc");
    add_start_and_end<&libc>(w);
    w.export_symbol("which_libc", libc.function(w, "which_libc", &libc_which));
    CHECK(good(libc.load(w.finish().file, "/app0/sce_module/libc.prx")));
}
static void load_program() {
    ImageWriter w(ImageKind::Program, "eboot");
    w.entry(eboot.function(w, "main", &eboot_main));
    g_slots.worker = eboot.function(w, "worker", &eboot_worker);
    g_slots.at_exit = eboot.function(w, "at_exit", &eboot_at_exit);
    w.function("room", FileBytes(0x200, 0x90), {.unwind = false});
    const auto layer = [&](const char* name) { return w.import("libTest", "libTest", name); };
    g_slots.thread = layer("testThread");
    g_slots.load = layer("testLoadStart");
    g_slots.symbol = layer("testSymbol");
    g_slots.unload = layer("testUnload");
    g_slots.exit = layer("testExit");
    g_slots.variable = layer("testVariable");
    g_slots.add_ten = w.import("libone", "libone", "add_ten");
    g_slots.shared = w.import("libone", "libone", "shared", SymbolKind::Data);
    g_slots.which_one = w.import("libshared", "libone", "which");
    g_slots.which_two = w.import("libshared", "libringa", "which");
    g_slots.replaced = w.import("libone", "libone", "replaced");
    g_slots.which_libc = w.import("libc", "libc", "which_libc");
    g_slots.only_the_layer = w.import("libc", "libc", "only_the_layer");
    g_slots.ring = w.import("libringa", "libringa", "ring");
    g_slots.missing = w.import("libNobody", "libNobody", "missing");
    g_slots.perhaps = w.import("libNobody", "libNobody", "perhaps", SymbolKind::Function, Binding::Weak);
    g_slots.index_one = w.import_thread_index("libone", "libone", "variable_of_one");
    FileBytes initial;
    for (const uint32_t v : {21u, 22u}) nue::ps4test::append(initial, v);
    w.thread_storage(initial, 24, 8);
    w.process_parameters({.process_name = "eboot", .main_thread_name = "TestMain", .main_thread_priority = 600, .main_thread_stack = 0x40000, .flexible_memory = 0x10000000});
    CHECK(good(eboot.load(w.finish().file, "/app0/eboot.bin")));
}

static std::atomic<int> g_told{0};
TEST_CASE(title) {
    add_library("libTest", "libTest", kTest, std::size(kTest));
    add_library("libc", "libc", kLibc, std::size(kLibc));
    override_import("libone", "replaced", host<&replacement>("replacement"));
    load_one();
    load_late();
    load_program();
    load_ring();
    load_libc();
    if (!one.loaded || !late.loaded || !eboot.loaded || !ring_a.loaded || !ring_b.loaded || !libc.loaded) return;
    std::string error;
    CHECK(link_modules(&error));
    CHECK_STR(error.c_str(), "");

    // what is known now
    CHECK(eboot.loaded->program && eboot.loaded->handle == 0 && module_by_handle(0) == eboot.loaded);
    CHECK(one.loaded->handle > 0 && late.loaded->handle == one.loaded->handle + 1 && module_by_handle(late.loaded->handle) == late.loaded && !module_by_handle(kFirstSystemModule));
    CHECK(one.loaded->needed && ring_a.loaded->needed && ring_b.loaded->needed && libc.loaded->needed && !late.loaded->needed);
    CHECK(module_named("libone.prx") == one.loaded && module_named("libone") == one.loaded && module_named("/app0//sce_module/./libone.prx") == one.loaded);
    CHECK(!module_named("/app0/libone.prx") && !module_named("libtwo") && !module_named("") && module_named("/app0/eboot.bin") == eboot.loaded);
    CHECK(module_at(eboot.image) == eboot.loaded && module_at(one.image + one.loaded->size - 1) == one.loaded && !module_at(reinterpret_cast<uint64_t>(&error)));
    int visited = 0;
    for_each_module([&](const Module& m) { CHECK(m.program == (visited == 0)); CHECK(module_by_handle(m.handle) == &m); ++visited; });
    CHECK_EQ(visited, 9);
    CHECK(eboot.loaded->tls_module == 1 && eboot.loaded->tls_offset == 24);                  // whatever the order they were loaded in
    CHECK(one.loaded->tls_module > 1 && one.loaded->tls_offset % 32 == 0 && one.loaded->tls_offset >= 24 + 0x40);
    CHECK(one.loaded->tls_bytes == 0x40 && one.loaded->tls_file_bytes == 8);
    CHECK(late.loaded->tls_module > 1 && late.loaded->tls_module != one.loaded->tls_module && ring_a.loaded->tls_module == 0);
    CHECK(one.loaded->init_array.size() == 1 && one.loaded->init_array[0] == one.image + one.constructor && one.loaded->fini_array.empty());
    CHECK(eboot.loaded->sdk_version == 0x05508001 && one.loaded->sdk_version == 0x05508001);
    CHECK(eboot.loaded->process_param && one.loaded->module_param && !one.loaded->process_param);
    CHECK(one.loaded->segments.size() == 3);
    if (one.loaded->segments.size() == 3) {
        CHECK_EQ(one.loaded->segments[0].protection, kCpuRead | kCpuExecute);
        CHECK_EQ(one.loaded->segments[1].protection, kCpuRead);                                // relocated, and not to be written again
        CHECK_EQ(one.loaded->segments[2].protection, kCpuRead | kCpuWrite);
        CHECK_EQ(one.loaded->segments[2].address, one.image + 0xC000);
    }
    CHECK_EQ(find_symbol(*one.loaded, nid_of("module_start")), one.image + one.start);
    CHECK(!find_symbol(*one.loaded, nid_of("late_next")) && !find_symbol(*eboot.loaded, nid_of("add_ten")));
    CHECK_EQ(x64_load_plain<uint32_t>(find_symbol(*one.loaded, nid_of("variable_of_one"))), 112);          // this thread's
    const ProgramParameters p = program_parameters();
    CHECK(p.process_name == "eboot" && p.main_thread_name == "TestMain" && p.main_thread_priority == 600 && p.main_thread_stack == 0x40000 && p.flexible_memory == 0x10000000);
    CHECK_EQ(start_module(current(), *eboot.loaded, 0, 0), -1);

    int code = -1;
    CHECK(!wait_title(0, &code) && !wait_title(~0u, &code));             // not started: nothing to wait for
    x64::set_fatal_handler([](const char* text) { g_stopped = text; exit_thread(13); });
    set_exit_handler([](int c) { g_told = c; exit_thread(0); });
    TitleOptions options;
    options.arguments = {"first", "second one"};
    CHECK(start_title(options));
    CHECK(!start_title(options));
    CHECK(wait_title(100'000, &code));
    x64::set_fatal_handler(nullptr);
    CHECK(code == 37 && g_told == 37);
    std::lock_guard lock(g_notes_mutex);
    CHECK_STR(g_notes.c_str(), "libc+ libringa+ libringb+ libone+ main liblate+ liblate- liblate+ liblatex liblate+ handler liblate- libone- libringb- libringa- libc- ");
}

// ---------------------------------------------------------------------------------------------------- modules that come later
static std::atomic<int> g_slow_starts{0};
static void slow_start(X64Context& c) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    ++g_slow_starts;
    back(c, 8);
}
TEST_CASE(later) {
    std::string error;
    ImageWriter second(ImageKind::Program, "second");
    const FileBytes program = second.finish().file;
    CHECK(!load_module(program.data(), program.size(), {"/app0/second.bin", nullptr}, &error) && says(error, "it is a program, and /app0/eboot.bin is loaded already"));

    // one that cannot be linked does not take the others with it
    ImageWriter broken(ImageKind::SharedObject, "libbroken");
    broken.import_thread_index("libone", "libone", "no_such_variable");
    const FileBytes bad = broken.finish().file;
    const Module* b = load_module(bad.data(), bad.size(), {"/app0/libbroken.prx", nullptr}, &error);
    ImageWriter w(ImageKind::SharedObject, "libslow");
    w.init(slow.function(w, "init", &slow_start));
    CHECK(good(slow.load(w.finish().file, "/app0/libslow.prx")));
    if (!b || !slow.loaded) { CHECK(b && slow.loaded); return; }
    CHECK_EQ(start_module(current(), *slow.loaded, 0, 0), -1);           // not linked yet
    CHECK(!link_modules(&error) && says(error, "/app0/libbroken.prx: nobody has the thread-local variable libone!"));
    CHECK(link_modules(&error));
    CHECK_EQ(start_module(current(), *b, 0, 0), -1);

    std::atomic<int> right{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) threads.emplace_back([&] { if (start_module(current(), *slow.loaded, 0, 0) == 8) ++right; });
    for (std::thread& t : threads) t.join();
    CHECK(right == 4 && g_slow_starts == 1 && slow.loaded->started);
    CHECK(unload_module(*slow.loaded) && !unload_module(*slow.loaded) && !slow.loaded->started);
}

// Where the title is when it stops: the image and the place in it.
TEST_CASE(places) {
    X64Context& c = current();
    const uint64_t top = c.r[RSP];
    guest::Stops stops;
    std::string text;
    x64_push64(c, one.image + 0x234);
    try { x64_unhandled(c, 0xE06D7363, "Error", "gone"); } catch (const guest::Stopped& s) { text = s.text; }
    CHECK(says(text, "thrown at libone.prx+234") && says(text, "Error: gone"));
    c.r[RSP] = top;
    try { x64_trap(c, late.image + 0x18, "int3"); } catch (const guest::Stopped& s) { text = s.text; }
    CHECK(says(text, "liblate.prx+18: int3"));
    try { call_guest(c, one.image + 0x4001); } catch (const guest::Stopped& s) { text = s.text; }
    CHECK(says(text, "call to libone.prx+4001, where there is no function"));
    c.r[RSP] = top;
}

TEST_MAIN_BEGIN
    RUN(refused);
    RUN(unwind_data);
    RUN(title);
    RUN(later);
    RUN(places);
TEST_MAIN_END
