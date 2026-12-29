// The reader of PlayStation 4 images (image/elf.cpp, image/eh_frame.cpp): executables made with the image writer of the console's tests, unwind data written
// byte by byte, damaged files, and, on Linux, the libraries of this very process against the unwinder of its C++ runtime.
#include "analyse/program.h"
#include "image/image.h"
#include "nue_test.h"
#include "recomp/recompile.h"
#include "support/assembler.hpp"
#include "support/image_writer.hpp"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <utility>
#if defined(__linux__) && defined(__GLIBC__)
#include <link.h>
#endif

using namespace nue::x64recomp;
using namespace nue::ps4test;
using nue::legacy::ps4::nid_of;
namespace x64 = nue::x64test;

using Lines = std::vector<std::string>;
static std::string line(const char* format, ...) {
    char text[256];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    return text;
}
static unsigned long long ull(uint64_t v) { return v; }
static void same(const char* what, const Lines& got, const Lines& expected) {
    CHECK(got == expected);
    if (got == expected) return;
    std::printf("    %s\n", what);
    for (size_t i = 0; i < std::max(got.size(), expected.size()); ++i)
        std::printf("      %-60s %s\n", i < got.size() ? got[i].c_str() : "", i < expected.size() ? expected[i].c_str() : "");
}
static std::string hash_of(const char* name) { return std::string(std::string_view(nid_of(name))); }

static Lines imports_of(const Image& image) {
    Lines l;
    for (const Import& i : image.imports)
        l.push_back(line("%llx %s/%s %s %s", ull(i.slot), i.library.c_str(), i.module.c_str(), i.name.c_str(), i.function ? "function" : "data"));
    return l;
}
static Lines pointers_of(const Image& image) {
    Lines l;
    for (const PointerSlot& p : image.pointers) l.push_back(line("%llx: %llx", ull(p.slot), ull(p.target)));
    return l;
}
static Lines numbers(const std::vector<uint64_t>& list) {
    Lines l;
    for (const uint64_t v : list) l.push_back(line("%llx", ull(v)));
    return l;
}
static Lines functions_of(const Image& image) {
    Lines l;
    for (const UnwindFunction& u : image.unwind)
        l.push_back(line("%llx-%llx%s", ull(u.extent.begin), ull(u.extent.end), u.handler_data != kNone ? " with a table" : ""));
    return l;
}
static std::vector<uint64_t> resume_of(const Image& image) {
    std::vector<uint64_t> l;
    for (const ResumePoint& r : image.resume_points) { l.push_back(r.rva); CHECK(r.kind == ResumePoint::LandingPad); }
    return l;
}

// Code that calls through import slots and into functions; the writer fills in the distances.
struct Code {
    x64::Assembler a;
    std::vector<Reach> reaches;
    uint32_t here() const { return static_cast<uint32_t>(a.bytes.size()); }
    void op(ZydisMnemonic m, std::initializer_list<x64::Operand> operands = {}) { a.op(m, operands); }
    void slot(ZydisMnemonic m, uint64_t slot) { a.op(m, {x64::mem(8, ZYDIS_REGISTER_RIP, 0x100)}); reaches.push_back({a.bytes.size() - 4, slot}); }
    void call(uint64_t function) { a.byte(0xE8); a.value<int32_t>(0); reaches.push_back({a.bytes.size() - 4, function}); }
    void address(unsigned to, uint64_t target) {
        a.op(ZYDIS_MNEMONIC_LEA, {x64::gpr(64, to), x64::mem(8, ZYDIS_REGISTER_RIP, 0x100)});
        reaches.push_back({a.bytes.size() - 4, target});
    }
    void stack(int bytes) { a.op(bytes < 0 ? ZYDIS_MNEMONIC_SUB : ZYDIS_MNEMONIC_ADD, {x64::gpr(64, 4), x64::imm(bytes < 0 ? -bytes : bytes)}); }
};

struct Title {
    WrittenImage image;
    std::map<uint64_t, std::string> imports;
    std::map<uint64_t, uint64_t> pointers;
    Lines exports, functions;
    std::vector<uint64_t> initializers, pads;
    uint64_t start = 0, catcher = 0, ends = 0, twice = 0, again = 0, hidden = 0, thread = 0, table = 0, first_array = 0;
};

static Title make(ImageKind kind, uint64_t base = 0, UnwindHeader unwind = UnwindHeader::Whole) {
    Title t;
    WriterOptions options;
    options.link_base = base;
    options.file_alignment = 16;
    options.unwind = unwind;
    ImageWriter w(kind, "title", options);
    const auto bring = [&](const char* library, const char* module, const char* name, const std::string& known, SymbolKind what = SymbolKind::Function) {
        const uint64_t slot = w.import(library, module, name, what);
        t.imports[slot] = line("%llx %s/%s %s %s", ull(slot), library, module, known.c_str(), what == SymbolKind::Function ? "function" : "data");
        return slot;
    };
    const char* libc = "libSceLibcInternal";
    const uint64_t usleep = bring("libScePosix", "libkernel", "usleep", hash_of("usleep")), abort_ = bring(libc, libc, "abort", "abort");
    const uint64_t resume = bring(libc, libc, "_Unwind_Resume", "_Unwind_Resume"), setjmp_ = bring(libc, libc, "setjmp", "setjmp");
    const uint64_t caught = bring(libc, libc, "__cxa_begin_catch", hash_of("__cxa_begin_catch"));
    const uint64_t routine = bring(libc, libc, "__gxx_personality_v0", hash_of("__gxx_personality_v0"));
    bring(libc, libc, "_Stdout", hash_of("_Stdout"), SymbolKind::Data);

    const auto function = [&](const char* name, const Code& c, FunctionOptions more = {}) {
        more.reaches = c.reaches;
        const bool described = more.unwind, table = !more.call_sites.empty();
        const uint64_t rva = w.function(name, c.a.bytes, std::move(more));
        if (described) t.functions.push_back(line("%llx-%llx%s", ull(rva), ull(rva + c.a.bytes.size()), table ? " with a table" : ""));
        return rva;
    };
    const auto small = [&](const char* name, int answer, bool described = true) {
        Code c;
        c.op(ZYDIS_MNEMONIC_MOV, {x64::gpr(32, 0), x64::imm(answer)});
        c.a.ret();
        FunctionOptions o;
        o.unwind = described;
        return function(name, c, o);
    };
    const uint64_t leaf = small("leaf", 1), first = small("first", 2), init = small("init", 3), constructor = small("constructor", 4);
    t.hidden = small("hidden", 5, false);                                  // no unwind data: only a pointer leads there
    const uint64_t fini = small("fini", 6), destructor = small("destructor", 7);
    const uint64_t buffer = w.zeros(0x100), counter = w.data(uint64_t(77));

    Code throws;
    throws.stack(-8);
    throws.slot(ZYDIS_MNEMONIC_CALL, usleep);
    throws.stack(8);
    throws.a.ret();
    const uint64_t thrower = function("thrower", throws);
    {
        Code c;
        const x64::Label out = c.a.label();
        std::vector<CallSite> sites;
        c.op(ZYDIS_MNEMONIC_PUSH, {x64::gpr(64, 3)});
        for (int i = 0; i < 2; ++i) { const uint32_t from = c.here(); c.call(thrower); sites.push_back({from, c.here() - from, 0, 0}); }
        c.op(ZYDIS_MNEMONIC_XOR, {x64::gpr(32, 0), x64::gpr(32, 0)});
        c.a.bind(out);
        c.op(ZYDIS_MNEMONIC_POP, {x64::gpr(64, 3)});
        c.a.ret();
        for (int i = 0; i < 2; ++i) {                                      // the first catches, the second cleans up and goes on throwing
            sites[size_t(i)].landing_pad = c.here();
            sites[size_t(i)].action = i == 0;
            c.op(ZYDIS_MNEMONIC_MOV, {x64::gpr(64, 7), x64::gpr(64, 0)});
            c.slot(ZYDIS_MNEMONIC_CALL, i ? resume : caught);
            if (i == 0) { c.op(ZYDIS_MNEMONIC_MOV, {x64::gpr(32, 0), x64::imm(1)}); c.a.jump(out); }
        }
        c.a.finish();
        FunctionOptions o;
        o.personality = routine;
        o.call_sites = sites;
        o.actions = {1, 0};
        o.types = {0};
        t.catcher = function("catcher", c, o);
        for (const CallSite& s : sites) t.pads.push_back(t.catcher + s.landing_pad);
    }
    {
        Code c;                                                            // what is behind the call is not reached, if the reader knows the name
        c.stack(-8);
        c.slot(ZYDIS_MNEMONIC_CALL, abort_);
        c.stack(8);
        c.a.ret();
        t.ends = function("ends", c);
    }
    {
        Code c;
        c.stack(-8);
        c.address(7, buffer);
        c.slot(ZYDIS_MNEMONIC_CALL, setjmp_);
        const uint32_t again = c.here();
        c.stack(8);
        c.a.ret();
        t.twice = function("twice", c);
        t.again = t.twice + again;
    }
    {
        Code c;
        c.stack(-8);
        for (const uint64_t f : {t.catcher, t.twice, t.ends}) c.call(f);
        c.stack(8);
        c.a.ret();
        t.start = function("start", c);
    }

    const bool fixed = kind == ImageKind::Fixed;
    const auto pointer = [&](uint64_t at, uint64_t target) { if (!fixed) t.pointers[at] = target; };
    t.table = w.data_bytes(Bytes(16), 8);
    const uint64_t targets[] = {t.hidden, leaf};
    for (size_t i = 0; i < 2; ++i) { w.pointer(t.table + 8 * i, targets[i]); pointer(t.table + 8 * i, targets[i]); }
    w.export_symbol("title_run", leaf);
    const uint32_t variable = w.export_symbol("title_counter", counter, SymbolKind::Data, 8);
    w.export_symbol("title_thread", 4, SymbolKind::Thread, 4);
    w.plain_symbol("module_start", init);
    w.plain_symbol("not_exported", leaf, Binding::Local);
    t.exports = {line("%llx %s function", ull(leaf), hash_of("title_run").c_str()), line("%llx %s", ull(counter), hash_of("title_counter").c_str()),
                 line("%llx %s", ull(kNone), hash_of("title_thread").c_str()), line("%llx module_start function", ull(init))};
    if (!fixed) {                                                          // without these the analysis has to look for addresses in the data by itself
        const uint64_t places = w.data_bytes(Bytes(32), 8);
        w.relocation(Rel::Address64, places, variable, 4);
        w.relocation(Rel::GlobalData, places + 8, variable, 4);            // the console does not look at the addend here
        w.relocation(Rel::Relative, places + 16, 0, int64_t(base + leaf)); // written twice: the later one counts
        w.relocation(Rel::Address64, places + 16, 0, int64_t(base + counter));
        w.relocation(Rel::Pc32, places + 24, variable, 0);
        pointer(places, counter + 4);
        pointer(places + 8, counter);
        pointer(places + 16, counter);
    }
    t.thread = w.thread_storage({1, 2, 3, 4, 5, 6, 7, 8}, 0x20, 16);
    w.thread_index(4);
    w.import_thread_index("libSceTest", "libSceTest", "other");

    t.first_array = w.preinit_array({first});
    const uint64_t init_array = w.init_array({constructor, leaf}), fini_array = w.fini_array({destructor});
    pointer(t.first_array, first);
    pointer(init_array, constructor);
    pointer(init_array + 8, leaf);
    pointer(fini_array, destructor);
    w.init(init);
    w.fini(fini);
    w.entry(t.start);
    t.initializers = {first, init, constructor, leaf, fini, destructor};
    t.image = w.finish();
    return t;
}

static Image loaded(const Bytes& file) {
    Image image;
    std::string error;
    CHECK(read_elf(file, image, error));
    if (!error.empty()) std::printf("    %s\n", error.c_str());
    return image;
}

TEST_CASE(everything_of_a_title) {
    const struct { ImageKind kind; uint64_t base; } kinds[] = {
        {ImageKind::Program, 0}, {ImageKind::Program, 0x400000}, {ImageKind::SharedObject, 0}, {ImageKind::Fixed, 0x400000}};
    for (const auto& [kind, base] : kinds)
    for (const UnwindHeader unwind : {UnwindHeader::Whole, UnwindHeader::Early, UnwindHeader::TableOnly})
    for (const bool self : {false, true}) {
        const Title t = make(kind, base, unwind);
        const WrittenImage& written = t.image;
        const Image image = loaded(self ? self_of(written.file) : written.file);
        CHECK(image.format == ImageFormat::Elf && image.abi == Abi::SysV);
        CHECK_EQ(image.preferred_base, base);
        CHECK_EQ(image.relocatable, kind != ImageKind::Fixed);
        CHECK_EQ(image.entry, kind == ImageKind::SharedObject ? kNone : t.start);
        CHECK_EQ(image.tls_template, t.thread);
        CHECK_EQ(image.memory.size(), written.extent);

        Lines sections, expected;
        Bytes memory(written.extent);
        for (const Section& s : image.sections)
            sections.push_back(line("%llx+%llx %c%c%c ", ull(s.rva), ull(s.size), s.read ? 'r' : '-', s.write ? 'w' : '-', s.execute ? 'x' : '-') + s.name);
        const std::pair<const WrittenImage::Part&, const char*> parts[] = {
            {written.code, "r-x .text"}, {written.relro, "r-- .relro"}, {written.data, "rw- .data"}};
        for (const auto& [part, what] : parts) {
            expected.push_back(line("%llx+%llx %s", ull(part.rva), ull(part.memory_bytes), what));
            std::copy_n(written.file.begin() + ptrdiff_t(part.file), part.file_bytes, memory.begin() + ptrdiff_t(part.rva));
        }
        same("segments", sections, expected);
        CHECK(image.memory == memory);

        Lines imports, pointers, exports;
        for (const auto& [slot, text] : t.imports) imports.push_back(text);
        for (const auto& [slot, target] : t.pointers) pointers.push_back(line("%llx: %llx", ull(slot), ull(target)));
        for (const Export& e : image.exports) exports.push_back(line("%llx %s%s", ull(e.rva), e.name.c_str(), e.function ? " function" : ""));
        same("imports", imports_of(image), imports);
        same("pointers", pointers_of(image), pointers);
        same("exports", exports, t.exports);
        same("initializers", numbers(image.initializers), numbers(t.initializers));
        same("functions", functions_of(image), t.functions);
        same("landing pads", numbers(resume_of(image)), numbers(t.pads));
        for (const UnwindFunction& u : image.unwind)
            CHECK(!u.fragment && (u.handler_data == kNone || (image.memory[u.handler_data] == 0xFF && image.memory[u.handler_data + 1] == 0x9B)));
    }
}

TEST_CASE(names_that_the_analysis_knows) {
    const char* const names[] = {
        "abort", "exit", "_exit", "quick_exit", "_Exit", "longjmp", "siglongjmp", "__cxa_throw", "__cxa_rethrow", "__cxa_bad_cast", "__cxa_bad_typeid",
        "__cxa_pure_virtual", "_Unwind_Resume", "__stack_chk_fail", "__assert_fail", "__assert", "setjmp", "_setjmp", "sigsetjmp",
        "sceKernelDebugRaiseException", "sceKernelTerminateProcess", "sceKernelUsleep"};
    ImageWriter w(ImageKind::Program, "names");
    w.function("start", {0xC3});
    for (const char* name : names) w.import("library", "module", name);
    const uint32_t symbol = w.import_symbol("library", "module", "table", SymbolKind::Function, Binding::Weak);
    const uint64_t place = w.data_bytes(Bytes(16), 8);
    w.relocation(Rel::Address64, place, symbol);
    w.relocation(Rel::Address64, place + 8, symbol, 16);                   // 16 bytes behind it: whatever it is, not a function
    const Image image = loaded(w.finish().file);
    Lines imports, expected(std::begin(names), std::end(names));
    for (const Import& i : image.imports) imports.push_back(i.name + (i.function ? "" : " is data"));
    expected.back() = "1jfXLRVzisc";
    expected.push_back(hash_of("table"));
    expected.push_back(hash_of("table") + " is data");
    same("imports", imports, expected);
}

TEST_CASE(constructors_that_stand_for_nothing) {
    const Title t = make(ImageKind::Fixed, 0x400000);
    const uint64_t slot = t.image.file_offset(t.first_array);
    const std::vector<uint64_t> others(t.initializers.begin() + 1, t.initializers.end());
    for (const uint64_t nothing : {uint64_t(0), ~uint64_t(0)}) {
        Bytes file = t.image.file;
        put(file, slot, nothing);
        same("initializers", numbers(loaded(file).initializers), numbers(others));
    }
}

TEST_CASE(the_analysis_and_the_tool_take_it) {
    namespace fs = std::filesystem;
    for (const ImageKind kind : {ImageKind::Program, ImageKind::SharedObject, ImageKind::Fixed}) {
        const Title t = make(kind, kind == ImageKind::Fixed ? 0x400000 : 0);
        Program program;
        program.image = loaded(t.image.file);
        program.image.name = "title";
        CHECK(analyse(program));
        for (const std::string& p : program.problems) std::printf("    %s\n", p.c_str());
        for (const auto& [name, rva] : t.image.functions) {
            CHECK(program.function_at(rva) != nullptr);
            if (!program.function_at(rva)) std::printf("    %s\n", name.c_str());
        }
        const auto resume = [&](uint64_t rva) {
            const Function* f = program.function_at(rva);
            return numbers(f ? f->resume : std::vector<uint64_t>());
        };
        same("ways into the function that catches", resume(t.catcher), numbers(t.pads));
        same("ways into the function that calls setjmp", resume(t.twice), numbers({t.again}));
        for (const auto& [rva, steps] : {std::pair(t.ends, size_t(2)), std::pair(t.start, size_t(4))}) {         // the call that does not come back is the last
            const Function* f = program.function_at(rva);
            CHECK(f && f->no_return);
            CHECK_EQ(f ? f->steps.size() : 0, steps);
        }
        for (const bool self : {false, true}) {
            const fs::path folder = "nue_test_image_elf";
            fs::remove_all(folder);
            fs::create_directories(folder);
            const Bytes file = self ? self_of(t.image.file) : t.image.file;
            std::ofstream(folder / "eboot.bin", std::ios::binary).write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
            Config config;
            config.image_path = (folder / "eboot.bin").string();
            config.name = "title";
            config.out_dir = (folder / "code").string();
            CHECK_EQ(recompile(config), 0);
            CHECK(fs::exists(folder / "code" / "title.h"));
            fs::remove_all(folder);
        }
    }
}

// ---- unwind data written byte by byte: the forms that ImageWriter does not write
struct Frames {
    static constexpr uint64_t kFrame = 0x1000, kTables = 0x2000, kHeader = 0x2800, kEnd = 0x3000;             // before that code; kTables: of landing pads
    struct Kind { const char* letters = "zR"; uint8_t code = 0x1B, table = 0xFF, routine = 0x9B, version = 1; bool extended = false; };
    Image image;
    uint64_t at = kFrame, parent = 0, header = kNone;
    Kind kind;
    std::vector<std::pair<uint64_t, uint64_t>> entries;                    // function and entry

    explicit Frames(uint64_t base = 0) {
        image.memory.assign(kEnd, 0);
        image.preferred_base = base;
        image.sections = {{".text", 0, kFrame, true, false, true}, {".rodata", kFrame, kEnd - kFrame, true, false, false}};
    }
    template <class T> void add(T v) { std::memcpy(image.memory.data() + at, &v, sizeof v); at += sizeof v; }
    void leb(uint64_t v, size_t at_least = 1) { Bytes b; uleb(b, v, at_least); for (const uint8_t c : b) add(c); }
    void number(uint8_t form, uint64_t v) {
        switch (form & 15) {
        case 1: leb(v); break;
        case 9:
            for (int64_t s = int64_t(v);;) {
                const uint8_t low = s & 0x7F;
                s >>= 7;
                const bool last = s == (low & 0x40 ? -1 : 0);
                add(uint8_t(low | (last ? 0 : 0x80)));
                if (last) break;
            }
            break;
        case 2: case 10: add(uint16_t(v)); break;
        case 3: case 11: add(uint32_t(v)); break;
        default: add(v); break;
        }
    }
    void address(uint8_t form, uint64_t target) { number(form, (form & 0x70) == 0x10 ? target - at : target + image.preferred_base); }

    uint64_t open() { const uint64_t length = at; if (kind.extended) { add(~uint32_t(0)); add(uint64_t(0)); } else add(uint32_t(0)); return length; }
    void close(uint64_t length) {
        while (at % 4) add(uint8_t(0));
        const uint64_t end = std::exchange(at, kind.extended ? length + 4 : length);
        if (kind.extended) add(uint64_t(end - length - 12)); else add(uint32_t(end - length - 4));
        at = end;
    }
    void shared(const Kind& k) {
        kind = k;
        parent = at;
        const uint64_t length = open();
        add(uint32_t(0));
        add(k.version);
        for (const char* c = k.letters;; ++c) { add(*c); if (!*c) break; }
        for (const uint8_t v : {1, 0x78, 16}) add(v);
        if (k.letters[0] == 'z') {
            const uint64_t size = at;
            add(uint8_t(0));
            for (const char* c = k.letters + 1; *c; ++c) {
                if (*c == 'R') add(k.code);
                if (*c == 'L') add(k.table);
                if (*c == 'P') { add(k.routine); number(k.routine, 5); }
            }
            image.memory[size] = uint8_t(at - size - 1);
        }
        close(length);
    }
    void function(uint64_t begin, uint64_t bytes, uint64_t table = kNone) {
        entries.push_back({begin, at});
        const uint64_t length = open();
        add(uint32_t(at - parent));
        address(kind.code, begin);
        number(kind.code, bytes);
        if (kind.letters[0] == 'z') {
            const uint64_t size = at;
            add(uint8_t(0));
            if (kind.table != 0xFF) { if (table == kNone) number(kind.table, 0); else address(kind.table, table); }
            image.memory[size] = uint8_t(at - size - 1);
        }
        close(length);
    }
    void end() { add(uint32_t(0)); }
    // Ranges of calls {begin, bytes, landing pad, action}. The numbers of its size are longer than they need to be, as compilers write them.
    uint64_t table(uint64_t where, const std::vector<std::array<uint32_t, 4>>& calls, uint8_t form = 1, uint8_t from_form = 0xFF, uint64_t from = 0) {
        const uint64_t back = std::exchange(at, where);
        add(from_form);
        if (from_form != 0xFF) { if (from == kNone) number(from_form, 0); else address(from_form, from); }
        add(uint8_t(0x9B));
        leb(0x40, 3);
        add(form);
        const uint64_t size = std::exchange(at, at + 4);
        for (const auto& c : calls) { for (size_t i = 0; i < 3; ++i) number(form, c[i]); leb(c[3]); }
        const uint64_t bytes = std::exchange(at, size) - size - 4;
        leb(bytes, 4);
        at = back;
        return where;
    }
    void write_header(uint8_t frame_form = 0x1B, bool counted = true, bool searched = true) {
        at = header = kHeader;
        for (const uint8_t v : {uint8_t(1), frame_form, uint8_t(counted ? 3 : 0xFF), uint8_t(searched ? 0x3B : 0xFF)}) add(v);
        address(frame_form, kFrame);
        if (counted) add(uint32_t(entries.size()));
        if (searched) for (const auto& [begin, entry] : entries) { add(int32_t(begin - header)); add(int32_t(entry - header)); }
    }
    bool read(std::string& error) { return read_eh_frame(image, header, header == kNone ? 0 : at - header, error); }
    void check(const char* what, const Lines& functions, const std::vector<uint64_t>& pads = {}) {
        std::string error;
        CHECK(read(error));
        if (!error.empty()) std::printf("    %s: %s\n", what, error.c_str());
        same(what, functions_of(image), functions);
        same(what, numbers(resume_of(image)), numbers(pads));
    }
    void refuse(const char* says) {
        std::string error;
        CHECK(!read(error) && error.find(says) != error.npos);
        if (error.find(says) == error.npos) std::printf("    \"%s\", not \"%s\"\n", error.c_str(), says);
    }
};

TEST_CASE(every_form_of_an_address) {
    for (const uint8_t form : {0x00, 0x01, 0x02, 0x03, 0x04, 0x09, 0x0A, 0x0B, 0x0C, 0x10, 0x14, 0x19, 0x1A, 0x1B, 0x1C})
    for (const bool extended : {false, true}) {
        Frames f((form & 15) == 2 || (form & 15) == 10 ? 0 : 0x400000);    // 16 bits do not reach further
        f.shared({"zPLR", form, form, form, 1, extended});
        const uint64_t table = f.table(f.kTables, {{0, 4, 0x18, 1}, {4, 4, 0, 0}, {8, 4, 0x10, 0}}, form & 15);
        f.function(0x40, 0x20, table);
        f.function(0x80, 0x30);
        f.end();
        f.write_header(form < 0x10 ? 0x03 : 0x1B);
        const Lines expected = {"40-60 with a table", "80-b0"};
        f.check(line("form %x", form).c_str(), expected, {0x50, 0x58});
        f.header = kNone;                                                  // and found without a header
        f.check(line("form %x, no header", form).c_str(), expected, {0x50, 0x58});
    }
    Frames f;                                                              // an image that can be moved: the file has zeros, a relocation writes the address
    f.shared({"", 0x00});
    for (const uint64_t begin : {0x40, 0x80}) {
        f.image.pointers.push_back({f.at + 8, begin});
        f.function(begin, 0x10);
        const uint64_t zero = 0;
        std::memcpy(f.image.memory.data() + f.image.pointers.back().slot, &zero, 8);
    }
    f.end();
    f.write_header();
    f.check("relocated", {"40-50", "80-90"});
}

TEST_CASE(unwind_data_of_every_shape) {
    {
        Frames f;                                                          // several shared entries of several kinds; a header that has only the place
        f.shared({"zRS", 0x1B, 0xFF, 0x9B, 3});
        f.function(0x00, 0x10);
        f.shared({"zPLR", 0x1B, 0x1B, 0x00});
        f.function(0x30, 0x10, f.table(f.kTables, {{0, 8, 0x0C, 0}}, 3));
        f.function(0x10, 0x20, f.table(f.kTables + 0x100, {{0, 8, 4, 0}, {8, 8, 4, 3}}, 0x0A));
        f.end();
        f.write_header(0x1B, false, false);
        f.check("kinds", {"0-10", "10-30 with a table", "30-40 with a table"}, {0x14, 0x3C});
        f.image.memory[f.kHeader] = 9;
        f.check("no header of a version that is known", {"0-10", "10-30 with a table", "30-40 with a table"}, {0x14, 0x3C});
        f.header = f.kHeader + 0x100;                                      // names a place with nothing in it
        f.at = f.header + 0x20;
        f.check("a header somewhere else", {"0-10", "10-30 with a table", "30-40 with a table"}, {0x14, 0x3C});
    }
    {
        Frames f;                                                          // landing pads that count from elsewhere: a part of the function that was moved away
        f.shared({"zLR", 0x1B, 0x1B});
        f.function(0x100, 0x40, f.table(f.kTables, {{0, 8, 0x10, 0}, {8, 8, 0x18, 0}}, 1, 0x1B, 0x200));
        f.function(0x200, 0x40);
        f.end();
        f.write_header();
        f.check("moved away", {"100-140 with a table", "200-240"}, {0x210, 0x218});
        f.table(f.kTables, {{0, 8, 0x50, 0}}, 1, 0x1B, 0x200);
        f.refuse("landing pad is outside");
        f.table(f.kTables, {{0, 8, 0x208, 0}}, 1, 0x03, kNone);            // null: they are addresses
        f.check("addresses", {"100-140 with a table", "200-240"}, {0x208});
    }
    for (const bool table : {true, false}) {
        Frames f;                                                          // an end in the middle: the unwinder of a title goes by the table of the header
        f.shared({});
        f.function(0x10, 0x10);
        f.end();
        f.shared({});
        f.function(0x20, 0x10);
        f.end();
        f.write_header(0x1B, true, table);
        f.check("an end in the middle", table ? Lines{"10-20", "20-30"} : Lines{"10-20"});
        f.header = kNone;
        f.check("an end in the middle, no header", {"10-20", "20-30"});
    }
    {
        Frames f;                                                          // no end: as long as the header counts
        f.shared({});
        f.function(0x10, 0x10);
        f.function(0x20, 0x10);
        for (int i = 0; i < 8; ++i) f.add(0x55555555);
        f.write_header();
        f.check("no end", {"10-20", "20-30"});
        f.entries.push_back(f.entries.back());
        f.write_header();
        f.refuse("longer than what is left");
    }
    {
        Frames f(0x400000);                                                // what linkers leave of functions they dropped, and of functions they made one
        f.shared({"zLR", 0x1B, 0x1B});
        f.function(0 - f.image.preferred_base, 0x10);
        f.function(0x100, 0);
        f.function(0x00, 0x400);
        f.function(0x00, 0x10);
        f.function(0x10, 0x18);
        f.function(0x10, 0x10, f.table(f.kTables, {{0, 4, 8, 0}}));
        f.function(0x40, 0x30);
        f.function(0x60, 0x10);
        f.end();
        f.write_header();
        f.check("dropped", {"0-10", "10-28", "40-60", "60-70"});
    }
    {
        Frames f;
        f.end();
        f.write_header();
        f.check("nothing in it", {});
        Frames none;
        none.check("nothing at all", {});
    }
}

TEST_CASE(refused_unwind_data) {
    const struct { const char* says; std::function<void(Frames&)> write; } cases[] = {
        {"not about code", [](Frames& f) { f.shared({}); f.function(0x1100, 4); }},
        {"not about code", [](Frames& f) { f.shared({}); f.function(0xFF0, 0x20); }},
        {"unknown form", [](Frames& f) { f.shared({}); f.function(0, 4); f.shared({"zX"}); f.function(8, 4); }},
        {"unknown form", [](Frames& f) { f.shared({}); f.function(0, 4); f.shared({"R"}); f.function(8, 4); }},
        {"unknown form", [](Frames& f) { f.shared({}); f.function(0, 4); f.shared({"zR", 0x1B, 0xFF, 0x9B, 4}); f.function(8, 4); }},
        {"unknown form", [](Frames& f) { f.shared({}); f.function(0, 4); f.shared({"zR", 0x9B}); f.function(8, 4); }},
        {"shared one that is none", [](Frames& f) { f.shared({}); f.function(0, 4); f.parent += 4; f.function(8, 4); }},
        {"table of landing pads outside", [](Frames& f) { f.shared({"zLR", 0x1B, 0x1B}); f.function(0, 4, f.kEnd + 0x100); }},
        {"landing pad is outside", [](Frames& f) {
            f.shared({"zLR", 0x1B, 0x1B});
            f.function(0, 0x10, f.table(f.kTables, {{0, 4, 0x10, 0}}));
            f.function(0x10, 0x10);
        }},
        {"table of landing pads of a function is damaged", [](Frames& f) {
            f.shared({"zLR", 0x1B, 0x1B});
            f.function(0, 0x10, f.table(f.kTables, {{0, 4, 8, 0}}, 7));
        }},
        {"table of landing pads of a function is damaged", [](Frames& f) {
            f.shared({"zLR", 0x1B, 0x1B});
            f.function(0, 0x10, f.table(f.kTables, {{0, 4, 8, 0}}));
            f.image.memory[f.kTables + 6] = 0xFF;                          // the size of the calls: 4 bytes, now with another one
            f.image.memory[f.kTables + 9] = 0x7F;
        }},
        {"ends too early", [](Frames& f) { f.shared({}); f.function(0, 4); f.image.memory[f.entries[0].second + 16] = 0x7F; }},
        {"leads to no .eh_frame", [](Frames& f) { f.add(~uint64_t(0)); }},
    };
    for (const auto& c : cases) {
        Frames f;
        c.write(f);
        f.end();
        f.write_header();
        f.refuse(c.says);
    }
}

// ---- files with one mistake
static uint64_t relocation_at(const WrittenImage& w, uint64_t rva) {       // where the relocation of that slot is in the file
    for (const WrittenImage::Part& p : {w.relocations, w.jump_slots})
        for (uint64_t at = p.file; at < p.file + p.file_bytes; at += 0x18) if (get<uint64_t>(w.file, at) == w.link_base + rva) return at;
    wrong_image("no relocation of that slot");
}
constexpr uint32_t kLoad = 1, kDynamic = 2, kThread = 7, kUnwind = 0x6474E550, kTables = 0x61000000, kRelro = 0x61000010;       // program headers
constexpr uint64_t kOffset = 8, kAddress = 0x10, kInMemory = 0x28, kAlignment = 0x30;                       // and their fields

TEST_CASE(refused) {
    using W = const WrittenImage&;
    static const Title t = make(ImageKind::Program, 0x400000);
    static const uint64_t outside = 0x10000000;
    const struct { const char* says; void (*damage)(W, Bytes&); } cases[] = {
        {"too short", [](W, Bytes& f) { f.resize(3); }},
        {"ends in the header of the ELF", [](W, Bytes& f) { f.resize(0x30); }},
        {"not an ELF", [](W, Bytes& f) { f[0] = 'M'; }},
        {"another processor", [](W, Bytes& f) { put(f, 0x12, uint16_t(183)); }},
        {"another system", [](W, Bytes& f) { f[7] = 3; }},
        {"library of stubs", [](W, Bytes& f) { put(f, 0x10, uint16_t(0xFE0C)); }},
        {"has not been converted", [](W, Bytes& f) { put(f, 0x10, uint16_t(3)); }},
        {"no program headers", [](W, Bytes& f) { put(f, 0x38, uint16_t(0)); }},
        {"have a size that is not theirs", [](W, Bytes& f) { put(f, 0x36, uint16_t(0x20)); }},
        {"program headers are outside", [](W, Bytes& f) { put(f, 0x20, ~uint64_t(0) - 0x10); }},
        {"program headers are outside", [](W, Bytes& f) { put(f, 0x38, uint16_t(0xFFFF)); }},
        {"nothing to load", [](W w, Bytes& f) {
            for (const uint64_t at : {w.program_header(kLoad), w.program_header(kLoad, 1), w.program_header(kRelro)}) put(f, at, 4u);
        }},
        {"larger than the console takes", [](W w, Bytes& f) { put(f, w.program_header(kLoad, 1) + kInMemory, uint64_t(0x80000000)); }},
        {"more bytes in the file than in memory", [](W w, Bytes& f) { put(f, w.program_header(kLoad) + kInMemory, uint64_t(16)); }},
        {"starts inside a page", [](W w, Bytes& f) { put(f, w.program_header(kLoad) + kAddress, uint64_t(0x400010)); }},
        {"end of the address space", [](W w, Bytes& f) { put(f, w.program_header(kLoad, 1) + kAddress, ~uint64_t(0x3FFF)); }},
        {"does not have all of a segment", [](W w, Bytes& f) { put(f, w.program_header(kLoad) + kOffset, uint64_t(f.size() - 8)); }},
        {"does not have all of a segment", [](W w, Bytes& f) { put(f, w.program_header(kLoad) + kOffset, ~uint64_t(0) - 8); }},
        {"segments overlap", [](W w, Bytes& f) { put(f, w.program_header(kRelro) + kAddress, uint64_t(0x404000)); }},
        {"segments overlap", [](W w, Bytes& f) { put(f, w.program_header(kRelro) + kAddress, uint64_t(0x400000)); }},
        {"further apart", [](W w, Bytes& f) { put(f, w.program_header(kLoad, 1) + kAddress, uint64_t(0x90000000)); }},
        {"power of two", [](W w, Bytes& f) { put(f, w.program_header(kThread) + kAlignment, uint64_t(24)); }},
        {"template of the thread-local", [](W w, Bytes& f) { put(f, w.program_header(kThread) + kAddress, outside); }},
        {"not the tables that it speaks of", [](W w, Bytes& f) { put(f, w.program_header(kTables), 4u); }},
        {"all of the dynamic tables", [](W w, Bytes& f) { put(f, w.program_header(kTables) + kOffset, outside); }},
        {"all of the dynamic tables", [](W w, Bytes& f) { put(f, w.program_header(kDynamic) + kOffset, outside); }},
        {"one of an ordinary ELF", [](W w, Bytes& f) { put(f, w.dynamic_value(0x61000035) - 8, int64_t(5)); }},
        {"relocations have a size", [](W w, Bytes& f) { put(f, w.dynamic_value(0x61000033), uint64_t(16)); }},
        {"symbols have a size", [](W w, Bytes& f) { put(f, w.dynamic_value(0x6100003B), uint64_t(16)); }},
        {"kind without addends", [](W w, Bytes& f) { put(f, w.dynamic_value(0x6100002B), uint64_t(17)); }},
        {"and not its place", [](W w, Bytes& f) { put(f, w.dynamic_value(0x6100002F) - 8, int64_t(0x60000005)); }},
        {"outside the file, or ends", [](W w, Bytes& f) { put(f, w.dynamic_value(0x6100002F), outside); }},
        {"outside the file, or ends", [](W w, Bytes& f) { put(f, w.dynamic_value(0x61000031), uint64_t(0x19)); }},
        {"nothing that says how many", [](W w, Bytes& f) {
            for (const int64_t tag : {0x6100003F, 0x61000025, 0x6100003D}) put(f, w.dynamic_value(tag) - 8, int64_t(0x60000005));
        }},
        {"name of a library", [](W w, Bytes& f) { put(f, w.dynamic_value(0x61000015), 0x7FFFFFFFu); }},
        {"of a library or a module that the file does not name", [](W w, Bytes& f) { put(f, w.dynamic_value(0x61000015) + 6, uint16_t(77)); }},
        {"name of a symbol", [](W w, Bytes& f) { put(f, w.symbols.file + 0x18, 0x7FFFFFFFu); }},
        {"names a symbol", [](W w, Bytes& f) { put(f, w.relocations.file + 12, 0xFFFFu); }},
        {"R_X86_64_COPY", [](W w, Bytes& f) { put(f, w.relocations.file + 8, 5u); }},
        {"of a type that the console", [](W w, Bytes& f) { put(f, w.relocations.file + 8, 99u); }},
        {"relocation is outside", [](W w, Bytes& f) { put(f, w.relocations.file, uint64_t(0x3FFFFC)); }},
        {"points outside", [](W w, Bytes& f) { put(f, relocation_at(w, t.table) + 16, uint64_t(0x3FFFFF)); }},
        {"share some of their bytes", [](W w, Bytes& f) { put(f, relocation_at(w, t.table), w.link_base + t.table + 4); }},
        {"entry point", [](W w, Bytes& f) { put(f, 0x18, w.link_base + w.data.rva); }},
        {"starts or stops the module", [](W w, Bytes& f) { put(f, w.dynamic_value(0x0C), w.link_base + w.data.rva); }},
        {"table of constructors", [](W w, Bytes& f) { put(f, w.dynamic_value(0x1B), uint64_t(12)); }},
        {"table of constructors", [](W w, Bytes& f) { put(f, w.dynamic_value(0x19), outside); }},
        {"constructor or destructor is not", [](W w, Bytes& f) { put(f, relocation_at(w, t.first_array) + 16, w.link_base + w.data.rva); }},
        {"header of the unwind data is outside", [](W w, Bytes& f) { put(f, w.program_header(kUnwind) + kAddress, outside); }},
        {"refers to a shared one", [](W w, Bytes& f) { f[w.eh_frame.file + 9] = 'q'; }},
        {"not about code", [](W w, Bytes& f) { put(f, w.eh_frame.file + get<uint32_t>(f, w.eh_frame.file) + 4 + 12, 0x10000u); }},
    };
    const auto refuse = [](const Bytes& file, const char* path, const std::string& says) {
        Image image;
        image.path = path;
        std::string error;
        const bool good = read_elf(file, image, error);
        CHECK(!good && error.find(says) != error.npos);
        if (good || error.find(says) == error.npos) std::printf("    \"%s\", not \"%s\"\n", error.c_str(), says.c_str());
    };
    for (const auto& c : cases) {
        Bytes file = t.image.file;
        c.damage(t.image, file);
        refuse(file, "eboot.bin", c.says);
    }
    const Bytes self = self_of(t.image.file);
    refuse(self_of(t.image.file, {.encrypted = 0}), "folder/eboot.bin", "folder/eboot.bin is encrypted");
    refuse(self_of(t.image.file, {.compressed = 0}), "folder/eboot.bin", "folder/eboot.bin is compressed");
    refuse(self_of(t.image.file, {.encrypted = 0}), "", "the file is encrypted");
    refuse(Bytes(self.begin(), self.begin() + 0x10), "", "header of the SELF");
    refuse(Bytes(self.begin(), self.begin() + 0x30), "", "table of the SELF's segments");
    refuse(Bytes(self.begin(), self.end() - 1), "", "cut or damaged");

    Bytes counted = t.image.file;                                          // the hash table says how many symbols there are when the size does not
    put(counted, t.image.dynamic_value(0x6100003F) - 8, int64_t(0x60000005));
    CHECK(imports_of(loaded(counted)) == imports_of(loaded(t.image.file)));
}

// ---- damaged files: an error, or an image that does not contradict itself. Whoever comes after uses its numbers without a look.
static bool sound(const Image& image) {
    const auto rising = [](const auto& list, const auto& begin, const auto& end) {
        for (size_t i = 1; i < list.size(); ++i) if (begin(list[i]) < end(list[i - 1])) return false;
        return true;
    };
    bool good = rising(image.sections, [](const Section& s) { return s.rva; }, [](const Section& s) { return s.rva + s.size; })
             && rising(image.imports, [](const Import& i) { return i.slot; }, [](const Import& i) { return i.slot + 8; })
             && rising(image.pointers, [](const PointerSlot& p) { return p.slot; }, [](const PointerSlot& p) { return p.slot + 8; })
             && rising(image.unwind, [](const UnwindFunction& u) { return u.extent.begin; }, [](const UnwindFunction& u) { return u.extent.end; })
             && rising(image.resume_points, [](const ResumePoint& r) { return r.rva; }, [](const ResumePoint& r) { return r.rva + 1; });
    for (const Section& s : image.sections) good = good && s.size && image.inside(s.rva, s.size);
    for (const Import& i : image.imports)
        good = good && image.inside(i.slot, 8)
            && !std::any_of(image.pointers.begin(), image.pointers.end(), [&](const PointerSlot& p) { return p.slot == i.slot; });
    for (const PointerSlot& p : image.pointers) good = good && image.inside(p.slot, 8) && image.inside(p.target);
    for (const Export& e : image.exports)
        good = good && (e.rva == kNone ? !e.function : image.inside(e.rva) && (!e.function || image.executable(e.rva)));
    for (const uint64_t rva : image.initializers) good = good && image.executable(rva);
    for (const UnwindFunction& u : image.unwind)
        good = good && u.extent.begin < u.extent.end && image.executable(u.extent.begin)
            && image.section_of(u.extent.begin) == image.section_of(u.extent.end - 1) && !u.fragment
            && (u.handler_data == kNone || image.inside(u.handler_data));
    const auto has = [&](uint64_t rva) {
        return std::any_of(image.unwind.begin(), image.unwind.end(), [&](const UnwindFunction& u) { return rva >= u.extent.begin && rva < u.extent.end; });
    };
    for (const ResumePoint& r : image.resume_points) good = good && has(r.rva);
    return good && (image.entry == kNone || image.executable(image.entry)) && (image.tls_template == kNone || image.inside(image.tls_template));
}

// The memory that the image of a file takes. A damaged one can ask for 2 GB of it, which shows nothing and takes its time.
static uint64_t memory_of(const Bytes& f) {
    if (f.size() < 0x40) return 0;
    const uint64_t elf = get<uint32_t>(f, 0) == 0x1D3D154F ? 0x20 + uint64_t(get<uint16_t>(f, 0x18)) * 0x20 : 0;
    if (f.size() < elf + 0x40) return 0;
    const uint64_t table = get<uint64_t>(f, elf + 0x20), count = get<uint16_t>(f, elf + 0x38);
    if (table > f.size() || f.size() < elf + table + count * 0x38) return 0;
    uint64_t low = ~uint64_t(0), high = 0;
    for (uint64_t at = elf + table; at < elf + table + count * 0x38; at += 0x38) {
        const uint32_t type = get<uint32_t>(f, at);
        const uint64_t address = get<uint64_t>(f, at + kAddress), bytes = get<uint64_t>(f, at + kInMemory);
        if ((type != kLoad && type != kRelro) || bytes == 0 || bytes > 0x7FFFFFFF || address > ~uint64_t(0) / 2) continue;         // refused, or not loaded
        low = std::min(low, address);
        high = std::max(high, address + bytes);
    }
    return high > low ? high - low : 0;
}

TEST_CASE(damaged_files) {
    size_t read = 0, refused = 0, skipped = 0;
    const auto attempt = [&](const Bytes& file) {
        if (memory_of(file) > 0x1000000) { ++skipped; return; }
        Image image;
        std::string error;
        if (!read_elf(file, image, error)) { ++refused; CHECK(!error.empty()); return; }
        ++read;
        CHECK(sound(image));
    };
    std::mt19937 random(4);
    const ImageKind kinds[] = {ImageKind::Program, ImageKind::SharedObject, ImageKind::Fixed};
    const UnwindHeader headers[] = {UnwindHeader::Whole, UnwindHeader::Early, UnwindHeader::TableOnly};
    for (size_t i = 0; i < 3; ++i) {
        const Title t = make(kinds[i], i == 2 ? 0x400000 : 0, headers[i]);
        const WrittenImage& w = t.image;
        CHECK(sound(loaded(w.file)));
        for (const bool self : {false, true}) {
            const Bytes whole = self ? self_of(w.file) : w.file;
            for (size_t n = 0; n < whole.size(); n += n < 0x400 ? 1 : 37) attempt(Bytes(whole.begin(), whole.begin() + ptrdiff_t(n)));
            Bytes file = whole;
            for (size_t at = 0; at < file.size(); ++at) {
                for (const uint8_t change : {0xFF, 0x01, 0x80}) { file[at] ^= change; attempt(file); file[at] = whole[at]; }
            }
            // Numbers thrown into what speaks of the rest: headers, dynamic table, symbols, relocations, unwind data.
            const WrittenImage::Part parts[] = {{0, 0, w.code.file, 0}, w.dynamic, w.tables, w.eh_frame, w.eh_frame_header};
            const uint64_t numbers[] = {0, 1, 4, 8, 0x4000, 0x8000, 0xC000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x400000, ~uint64_t(0), 0x61000010};
            for (int n = 0; n < 4000; ++n) {
                for (unsigned changes = 1 + random() % 3; changes--;) {
                    const WrittenImage::Part& p = parts[random() % std::size(parts)];
                    const uint64_t at = (p.file + random() % p.file_bytes) & ~uint64_t(3);
                    const uint64_t v = random() % 2 ? numbers[random() % std::size(numbers)] : random() % 0x10000;
                    if (random() % 2) put(file, at, uint32_t(v)); else if (at + 8 <= file.size()) put(file, at, v);
                }
                attempt(file);
                file = whole;
            }
        }
    }
    std::printf("    %zu refused, %zu read, %zu not tried\n", refused, read, skipped);
    CHECK(refused > 10000 && read > 10000);
}

// ---- the libraries of this process, as compilers and linkers of today made them
#if defined(__linux__) && defined(__GLIBC__)
struct Bases { void *text, *data, *function; };
extern "C" const void* _Unwind_Find_FDE(const void* pc, Bases* bases);     // of the C++ runtime: who answers when an exception looks for a function

static uint64_t caught_at;
__attribute__((noinline)) static void note() { caught_at = reinterpret_cast<uintptr_t>(__builtin_return_address(0)); }
__attribute__((noinline)) static void throws(int v) { if (v) throw v; }
__attribute__((noinline)) static int catches(int v) { try { throws(v); } catch (int) { note(); return 1; } return 0; }

TEST_CASE(this_process) {
    std::vector<dl_phdr_info> modules;
    dl_iterate_phdr([](dl_phdr_info* info, size_t, void* list) { static_cast<std::vector<dl_phdr_info>*>(list)->push_back(*info); return 0; }, &modules);
    CHECK_EQ(catches(1), 1);
    size_t functions = 0, places = 0, pads = 0;
    bool caught = false;
    for (const dl_phdr_info& m : modules) {
        if (std::strstr(m.dlpi_name, "vdso")) continue;
        Image image;
        image.preferred_base = m.dlpi_addr;
        uint64_t header = kNone, bytes = 0, extent = 0;
        for (unsigned i = 0; i < m.dlpi_phnum; ++i)
            if (m.dlpi_phdr[i].p_type == PT_LOAD) extent = std::max<uint64_t>(extent, m.dlpi_phdr[i].p_vaddr + m.dlpi_phdr[i].p_memsz);
        image.memory.assign(extent, 0);
        for (unsigned i = 0; i < m.dlpi_phnum; ++i) {
            const auto& h = m.dlpi_phdr[i];
            if (h.p_type == PT_GNU_EH_FRAME) { header = h.p_vaddr; bytes = h.p_memsz; }
            if (h.p_type != PT_LOAD) continue;
            std::memcpy(image.memory.data() + h.p_vaddr, reinterpret_cast<const void*>(m.dlpi_addr + h.p_vaddr), h.p_memsz);
            image.sections.push_back({"", h.p_vaddr, h.p_memsz, true, (h.p_flags & PF_W) != 0, (h.p_flags & PF_X) != 0});
        }
        std::string error;
        CHECK(read_eh_frame(image, header, bytes, error));
        if (!error.empty()) std::printf("    %s: %s\n", m.dlpi_name, error.c_str());
        const auto start_of = [&](uint64_t rva) {                          // of the function there, by the runtime
            Bases bases{};
            const void* found = _Unwind_Find_FDE(reinterpret_cast<const void*>(m.dlpi_addr + rva), &bases);
            return found ? uint64_t(reinterpret_cast<uintptr_t>(bases.function) - m.dlpi_addr) : kNone;
        };
        size_t wrong = 0;
        const auto compare = [&](uint64_t rva, uint64_t expected) {
            const uint64_t start = start_of(rva);
            if (start == expected || ++wrong > 3) return;
            std::printf("    %s: at %llx %llx, and the runtime says %llx\n", m.dlpi_name, ull(rva), ull(expected), ull(start));
        };
        const auto& list = image.unwind;
        for (const UnwindFunction& u : list) for (const uint64_t rva : {u.extent.begin, u.extent.end - 1}) compare(rva, u.extent.begin);
        for (const Section& s : image.sections) for (uint64_t rva = s.rva; s.execute && rva < s.rva + s.size; rva += 32, ++places) {
            const auto after = std::upper_bound(list.begin(), list.end(), rva, [](uint64_t v, const UnwindFunction& u) { return v < u.extent.begin; });
            compare(rva, after != list.begin() && rva < std::prev(after)->extent.end ? std::prev(after)->extent.begin : kNone);
        }
        CHECK_EQ(wrong, size_t(0));
        functions += image.unwind.size();
        pads += image.resume_points.size();
        for (const UnwindFunction& u : image.unwind) {
            const uint64_t rva = caught_at - m.dlpi_addr;
            if (rva < u.extent.begin || rva >= u.extent.end) continue;
            for (const ResumePoint& r : image.resume_points) caught = caught || (r.rva >= u.extent.begin && r.rva < rva && rva - r.rva < 64);
        }
        const Lines with = functions_of(image), points = numbers(resume_of(image));
        CHECK(read_eh_frame(image, kNone, 0, error));                      // the same without being told where it is
        if (!error.empty()) std::printf("    %s without its header: %s\n", m.dlpi_name, error.c_str());
        CHECK(functions_of(image) == with && numbers(resume_of(image)) == points);
    }
    CHECK(caught);                                                         // where the catch went on is just behind a landing pad
    std::printf("    %zu modules, %zu functions, %zu places looked up, %zu landing pads\n", modules.size(), functions, places, pads);
    CHECK(functions > 5000 && pads > 1000);
}
#endif

TEST_MAIN_BEGIN
    RUN(everything_of_a_title);
    RUN(names_that_the_analysis_knows);
    RUN(constructors_that_stand_for_nothing);
    RUN(the_analysis_and_the_tool_take_it);
    RUN(every_form_of_an_address);
    RUN(unwind_data_of_every_shape);
    RUN(refused_unwind_data);
    RUN(refused);
    RUN(damaged_files);
#if defined(__linux__) && defined(__GLIBC__)
    RUN(this_process);
#endif
TEST_MAIN_END
