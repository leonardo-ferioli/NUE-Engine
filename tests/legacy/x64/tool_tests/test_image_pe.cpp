// The reader of PE images (src/legacy/x64/image/pe.cpp, pdata.cpp, frame_handler.cpp) on an image that this file writes itself: every table, both forms of
// the C++ exception tables, functions in pieces; then the same image damaged in thousands of ways. On Windows also on this very program: what a real linker
// and compiler made, against what Windows made of it.
#include "analyse/program.h"
#include "image/pe.h"

#include "nue_test.h"

#include <algorithm>
#include <map>
#include <random>
#if defined(_WIN32) && defined(_M_X64)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
using namespace nue::x64recomp;

namespace {

constexpr uint64_t kBase = 0x140000000;
constexpr uint32_t kHeaders = 0x400, kText = 0x1000, kRdata = 0x2000, kData = 0x3000, kPdata = 0x5000, kReloc = 0x6000, kEnd = 0x7000;
constexpr uint32_t kOptional = 0x98, kSections = kOptional + 240;          // offsets in the file

// The code: functions of `nop` with a `ret` at the end. Those with an extent in Title::exceptions are in .pdata, the others are leaves of one `ret`.
enum Place : uint32_t {
    kPlain = 0x1000,
    kCxx3 = 0x1040, kCxx3Cold = 0x1080, kCxx3Colder = 0x1090,              // a function with two try blocks, a piece of it, and a piece chained to that piece
    kCatch3 = 0x10C0, kInner3 = 0x1100, kInner3Cold = 0x1120,              // its catch block, and the one of a try inside that block, which has a piece too
    kDestructor3 = 0x1140,
    kScopes = 0x1200, kFilter = 0x1240, kFinally = 0x1260,
    kCxx4 = 0x1300, kCxx4Cold = 0x1400, kCatch4 = 0x1440, kCoded4 = 0x1460, kFar4 = 0x1480, kDestructor4 = 0x14A0, kPointed4 = 0x14B0, kBlock4 = 0x14C0,
    kThunk3 = 0x1500, kJump = 0x1508, kThunkScopes = 0x1510, kThunk4 = 0x1518,                                      // handlers that jump to an import
    kWrapper3 = 0x1520, kWrapper4 = 0x1528, kOwnScopes = 0x1530, kCookie = 0x1538,                                  // handlers that are linked in
    kCookieUser = 0x1540, kPiece = 0x1560, kCallback = 0x1580, kExported = 0x1590, kScopes2 = 0x15C0, kSmall4 = 0x1600, kSmall4b = 0x1620,
};

// The numbers of a FuncInfo4.
struct Packed {
    std::vector<uint8_t> b;
    Packed& byte(unsigned v) { b.push_back(uint8_t(v)); return *this; }
    Packed& rva(uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> 8 * i)); return *this; }
    Packed& number(uint32_t v, int bytes = 1) {
        if (bytes == 5) return byte(0x0F).rva(v);
        const uint32_t whole = v << bytes | ((1u << (bytes - 1)) - 1);
        for (int i = 0; i < bytes; ++i) b.push_back(uint8_t(whole >> 8 * i));
        return *this;
    }
};

struct Title {
    struct Part { const char* name; uint32_t rva, size, raw_size, flags; };
    std::vector<uint8_t> memory = std::vector<uint8_t>(kEnd);              // the image as the reader has to map it
    std::vector<Part> parts;
    std::vector<RuntimeFunction> functions;
    std::map<uint32_t, uint32_t> unwinds;                                  // the UNWIND_INFO of a function
    uint32_t directories[16][2] = {};
    uint32_t next = kRdata;
    // what the tests damage
    uint32_t exports = 0, export_functions = 0, export_names = 0, imports = 0, first_names = 0, first_slots = 0, second_slots = 0, delayed = 0;
    uint32_t tls = 0, callbacks = 0;
    uint32_t states3 = 0, tries3 = 0, outer3 = 0, func_info3 = 0, states4 = 0, map4 = 0, pieces4 = 0, close4 = 0, distant4 = 0, tries4 = 0, func_info4 = 0;

    Title() {
        std::fill(memory.begin() + kText, memory.begin() + kRdata, uint8_t(0xCC));
        for (const uint32_t leaf : {kDestructor3, kFinally, kDestructor4, kPointed4, kBlock4, kWrapper3, kWrapper4, kOwnScopes, kCookie, kCallback, kExported})
            memory[leaf] = 0xC3;
        loader();
        exceptions();
        std::sort(functions.begin(), functions.end(), [](const RuntimeFunction& a, const RuntimeFunction& b) { return a.begin < b.begin; });
        for (size_t i = 0; i < functions.size(); ++i) put(uint32_t(kPdata + i * 12), functions[i]);
        const uint32_t pdata = uint32_t(functions.size() * 12 + 12);       // and an empty entry
        memory[kPdata + pdata + 5] = 0xAB;                                 // behind the end of the section, in its last page: Windows maps that too
        directory(3, kPdata, pdata);
        directory(5, kReloc, 36);
        parts = {{".code123", kText, 0x1000, 0x1000, 0x60000020}, {".rdata", kRdata, 0x1000, 0x1000, 0x40000040}, {".data", kData, 0x1800, 0x200, 0xC0000040},
                 {".pdata", kPdata, pdata, 0x400, 0x40000040}, {".empty", kReloc, 0, 0, 0x40000040}, {".reloc", kReloc, 36, 0x200, 0x42000040}};
    }

    template <class T> void put(uint32_t rva, const T& v) { std::memcpy(memory.data() + rva, &v, sizeof v); }
    void directory(unsigned i, uint32_t rva, uint32_t size) { directories[i][0] = rva; directories[i][1] = size; }
    uint32_t bytes(const std::vector<uint8_t>& v) {
        const uint32_t at = next;
        std::copy(v.begin(), v.end(), memory.begin() + at);
        next += uint32_t(v.size());
        return at;
    }
    uint32_t text(const char* s) { return bytes(std::vector<uint8_t>(s, s + std::strlen(s) + 1)); }
    template <class T> uint32_t list(std::initializer_list<T> v) {
        next = (next + sizeof(T) - 1) & ~uint32_t(sizeof(T) - 1);
        const uint32_t at = next;
        for (const T& one : v) { put(next, one); next += sizeof(T); }
        return at;
    }
    uint32_t words(std::initializer_list<uint32_t> v) { return list<uint32_t>(v); }
    uint32_t quads(std::initializer_list<uint64_t> v) { return list<uint64_t>(v); }

    void loader() {
        exports = words({0, 0, 0, 0, 5, 5, 3, 0, 0, 0});
        export_functions = words({kExported, 0, kData, kPlain, 0});
        put(export_functions + 16, text("other.thing"));
        const uint32_t title = text("title.exe"), a = text("elsewhere"), b = text("run"), c = text("table");
        export_names = words({a, b, c});
        const uint32_t ordinals = bytes({4, 0, 0, 0, 2, 0});
        put(exports + 12, title);
        put(exports + 28, export_functions);
        put(exports + 32, export_names);
        put(exports + 36, ordinals);
        directory(0, exports, next - exports);

        const auto hinted = [&](const char* s) { const uint32_t at = bytes({7, 0}); text(s); return uint64_t(at); };
        const uint64_t ordinal = 1ull << 63, cxx3 = hinted("__CxxFrameHandler3"), cxx4 = hinted("__CxxFrameHandler4");
        const uint64_t scopes = hinted("__C_specific_handler"), later = hinted("Later");
        first_names = quads({cxx3, ordinal | 23, cxx4, 0});
        first_slots = quads({cxx3, ordinal | 23, cxx4, 0});
        second_slots = quads({scopes, 0});                                 // a library without a table of names of its own
        const uint32_t late_names = quads({later, ordinal | 9, 0});
        const uint32_t runtime = text("vcruntime140.dll"), kernel = text("kernelx.dll"), late = text("late.dll");
        imports = words({first_names, 0, 0, runtime, first_slots, 0, 0, 0, kernel, second_slots, 0, 0, 0, 0, 0});
        delayed = words({1, late, kData + 0x80, kData + 0x40, late_names, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
        directory(1, imports, 60);
        directory(13, delayed, 64);
        jump_slot(kThunk3, first_slots);
        jump_slot(kThunk4, first_slots + 16);
        jump_slot(kThunkScopes, second_slots);
        memory[kJump] = 0xE9;
        put(kJump + 1, uint32_t(kThunkScopes - kJump - 5));

        callbacks = quads({kBase + kCallback, 0});
        tls = quads({kBase + kData + 0x60, kBase + kData + 0x70, kBase + kData + 0x90, kBase + callbacks});
        words({0x10, 0});
        directory(9, tls, 40);
        put(kData + 0x08, kBase + kPlain);
        put(kData + 0x10, kBase + kData);
        put(kData + 0x18, kBase + 0x100000);                               // an address, and not of this image
        put(kData + 0x28, kBase + kEnd - 1);
        const uint32_t back = next;
        next = kReloc;
        words({kData, 20});
        list<uint16_t>({0xA008, 0xA010, 0xA018, 0x3020, 0x0000, 0xA028});
        words({kRdata, 16});
        for (uint32_t i = 0; i < 4; ++i) list<uint16_t>({uint16_t(0xA000 | (tls - kRdata + 8 * i))});
        next = back;
    }

    void jump_slot(uint32_t at, uint32_t slot) { memory[at] = 0xFF; memory[at + 1] = 0x25; put(at + 2, slot - at - 6); }
    void lea(uint32_t at, uint8_t registers, uint32_t target) {
        memory[at] = 0x48;
        memory[at + 1] = 0x8D;
        memory[at + 2] = registers;
        put(at + 3, target - at - 7);
    }

    // An UNWIND_INFO with `codes` unwind codes, and what comes behind them.
    uint32_t unwind(unsigned version, unsigned flags, unsigned codes, std::initializer_list<uint32_t> after) {
        const uint32_t at = words({version | flags << 3 | 4 << 8 | codes << 16});
        for (unsigned i = 0; i < (codes + 1) / 2; ++i) words({0x11111111});
        words(after);
        return at;
    }
    void function(uint32_t begin, uint32_t end, uint32_t info) {
        std::fill(memory.begin() + begin, memory.begin() + end - 1, uint8_t(0x90));
        memory[end - 1] = 0xC3;
        functions.push_back({begin, end, info});
        unwinds[begin] = info;
    }

    void exceptions() {
        function(kPlain, 0x1020, unwind(1, 0, 1, {}));
        function(kPiece, 0x1570, kPdata + 1);                              // refers to the entry of kPlain, the first one
        function(kCookieUser, 0x1560, unwind(1, 3, 1, {kCookie, 0x30}));

        function(kScopes, 0x1240, unwind(2, 3, 3, {kJump, 3, kScopes + 4, kScopes + 8, kFilter, kScopes + 0x30, kScopes + 8, kScopes + 8, 1, kScopes + 0x38,
                                                  kScopes + 0x10, kScopes + 0x20, kFinally, 0}));
        function(kFilter, 0x1250, unwind(1, 0, 0, {}));
        function(kScopes2, 0x15E0, unwind(1, 1, 0, {kOwnScopes, 1, kScopes2, kScopes2 + 8, 1, kScopes2 + 0x10}));

        // One FuncInfo for the function and its catch blocks; the function's handler is one that is linked in, theirs the import, as with stack cookies.
        states3 = words({~0u, kDestructor3, ~0u, 0, 1, 0, 1, kDestructor3});
        outer3 = words({0, 0, 0, kCatch3, 0});
        const uint32_t inner = words({8, 0, 0, kInner3, 0});
        tries3 = words({0, 0, 1, 1, outer3, 2, 2, 3, 1, inner});
        func_info3 = words({0x19930522, 4, states3, 2, tries3, 0, 0, 0, 0, 1});
        function(kCxx3, 0x1080, unwind(1, 3, 2, {kWrapper3, func_info3}));
        function(kCxx3Cold, 0x1090, unwind(1, 4, 1, {kCxx3, 0x1080, unwinds[kCxx3]}));
        function(kCxx3Colder, 0x10A0, unwind(2, 4, 0, {kCxx3Cold, 0x1090, unwinds[kCxx3Cold]}));
        const uint32_t block = unwind(1, 3, 2, {kThunk3, func_info3});
        function(kCatch3, 0x10F0, block);
        function(kInner3, 0x1120, block);
        function(kInner3Cold, 0x1130, unwind(1, 4, 0, {kInner3, 0x1120, block}));
        lea(kCatch3 + 1, 0x05, kCxx3 + 0x20);                              // lea rax
        lea(kCatch3 + 9, 0x05, kCxx3Cold + 8);
        lea(kCatch3 + 17, 0x0D, kCxx3);                                    // lea rcx: the address of the function itself
        lea(kCatch3 + 25, 0x15, kScopes + 0x10);                           // the inside of a function that has nothing to do with it
        lea(kCatch3 + 33, 0x05, kCatch3 + 2);
        lea(kInner3 + 3, 0x05, kCatch3 + 0x18);
        lea(kInner3Cold + 2, 0x05, kCxx3 + 0x28);

        states4 = bytes(Packed().number(4).number(0).number(3 << 2 | 1).rva(kDestructor4).number(0x12345, 3).number(9 << 2 | 2).rva(kPointed4)
                                .number(0xABCDEF, 4).number(5 << 2 | 3).rva(kBlock4).b);
        map4 = bytes(Packed().number(3).number(0).number(0).number(0x20).number(2).number(0xA0, 2).number(4).b);
        const uint32_t nothing = bytes(Packed().number(0).b);
        pieces4 = bytes(Packed().number(2).rva(kCxx4).rva(map4).rva(kCxx4Cold).rva(nothing).b);
        close4 = bytes(Packed().number(2).byte(0x27).number(~0u, 5).rva(0).number(300, 2).rva(kCatch4).number(0x10).number(0xE0, 2)
                               .byte(0).rva(kCoded4).b);
        distant4 = bytes(Packed().number(1).byte(0x18).rva(kFar4).rva(kCxx4Cold + 0x20).b);
        tries4 = bytes(Packed().number(2).number(0).number(1).number(2).rva(close4).number(0).number(0).number(3).rva(distant4).b);
        func_info4 = bytes(Packed().byte(0x1E).number(77, 5).rva(states4).rva(tries4).rva(pieces4).b);
        const uint32_t of_block = bytes(Packed().byte(0x01).rva(nothing).number(8).b);
        const uint32_t few = bytes(Packed().number(1).number(3).rva(kBlock4).b), short_map = bytes(Packed().number(1).number(2).number(1).b);
        const uint32_t small_info = bytes(Packed().byte(0x08).rva(few).rva(short_map).b);
        function(kCxx4, 0x1400, unwind(1, 3, 0, {kWrapper4, func_info4}));
        function(kCxx4Cold, 0x1440, unwind(1, 4, 0, {kCxx4, 0x1400, unwinds[kCxx4]}));
        function(kCatch4, 0x1460, unwind(1, 3, 0, {kWrapper4, of_block}));
        function(kCoded4, 0x1480, unwind(1, 0, 0, {}));
        function(kFar4, 0x14A0, unwind(1, 0, 0, {}));
        function(kSmall4, 0x1620, unwind(1, 3, 0, {kWrapper4, small_info}));
        function(kSmall4b, 0x1640, unwind(1, 3, 1, {kWrapper4, small_info}));
        lea(kCoded4 + 4, 0x05, kCxx4 + 0x80);
    }

    // The file, and where in it a place of the image is (below kHeaders both are the same).
    std::vector<uint8_t> file() const {
        std::vector<uint8_t> f(kHeaders);
        const auto set = [&](size_t at, auto v) { std::memcpy(f.data() + at, &v, sizeof v); };
        set(0, uint16_t(0x5A4D)), set(0x3C, 0x80u), set(0x80, 0x4550u);
        set(0x84, uint16_t(0x8664)), set(0x86, uint16_t(parts.size())), set(0x94, uint16_t(240)), set(0x96, uint16_t(0x22));
        set(kOptional, uint16_t(0x20B)), set(kOptional + 16, uint32_t(kPlain)), set(kOptional + 24, kBase), set(kOptional + 32, 0x1000u);
        set(kOptional + 36, 0x200u), set(kOptional + 56, kEnd), set(kOptional + 60, kHeaders), set(kOptional + 108, 16u);
        std::memcpy(f.data() + kOptional + 112, directories, sizeof directories);
        for (size_t i = 0; i < parts.size(); ++i) {
            const Part& p = parts[i];
            const size_t at = kSections + 40 * i;
            std::memcpy(f.data() + at, p.name, std::strlen(p.name));
            set(at + 8, p.size), set(at + 12, p.rva), set(at + 16, p.raw_size), set(at + 20, p.raw_size ? uint32_t(f.size()) : 0u), set(at + 36, p.flags);
            f.insert(f.end(), memory.begin() + p.rva, memory.begin() + p.rva + p.raw_size);
        }
        return f;
    }
    size_t offset(uint32_t rva) const {
        size_t at = kHeaders;
        if (rva < kHeaders) return rva;
        for (const Part& p : parts) { if (rva - p.rva < p.raw_size) return at + rva - p.rva; at += p.raw_size; }
        std::printf("the test damages a place that the file does not have: %x\n", unsigned(rva));
        std::exit(3);
    }
};

struct Patch { uint32_t rva, value, bytes = 4; };
std::vector<uint8_t> patched(const Title& t, std::vector<uint8_t> file, std::initializer_list<Patch> patches) {
    for (const Patch& p : patches) std::memcpy(file.data() + t.offset(p.rva), &p.value, p.bytes);      // low byte first
    return file;
}
bool load(const std::vector<uint8_t>& file, Image& image, std::string& error) {
    image = Image();
    error.clear();
    return read_pe(file, image, error);
}
Image loaded(const std::vector<uint8_t>& file) {
    Image image;
    std::string error;
    CHECK(load(file, image, error));
    CHECK_STR(error.c_str(), "");
    return image;
}
void check_list(const char* what, const std::vector<uint64_t>& have, const std::vector<uint64_t>& want) {
    CHECK(have == want);
    if (have == want) return;
    std::printf("    %s:", what);
    for (const uint64_t v : have) std::printf(" %llx", static_cast<unsigned long long>(v));
    std::printf("\n    expected:");
    for (const uint64_t v : want) std::printf(" %llx", static_cast<unsigned long long>(v));
    std::printf("\n");
}
std::vector<uint64_t> resume_of(const Image& image) {
    std::vector<uint64_t> list;
    for (const ResumePoint& r : image.resume_points) { list.push_back(r.rva); CHECK(r.kind == ResumePoint::CatchContinuation); }
    return list;
}
const std::vector<uint64_t> kResume = {kCxx3 + 0x20, kCxx3 + 0x28, kCxx3Cold + 8, kCatch3 + 0x18, kScopes + 0x30, kScopes + 0x38,
                                       kCxx4 + 0x10, kCxx4 + 0x80, kCxx4 + 0xE0, kCxx4Cold + 0x20, kScopes2 + 0x10};

}  // namespace

TEST_CASE(sections) {
    const Title t;
    const auto file = t.file();
    const Image image = loaded(file);
    CHECK(image.format == ImageFormat::Pe && image.abi == Abi::Win64 && image.relocatable);
    CHECK_EQ(image.preferred_base, kBase);
    CHECK_EQ(image.entry, uint64_t(kPlain));
    CHECK_EQ(image.memory.size(), size_t(kEnd));
    if (image.memory.size() != kEnd) return;
    CHECK(std::equal(image.memory.begin(), image.memory.begin() + kHeaders, file.begin()));
    CHECK(std::equal(image.memory.begin() + kText, image.memory.end(), t.memory.begin() + kText));        // .data's zeros and the byte behind .pdata too
    CHECK_EQ(image.sections.size(), 5u);                                                                  // one of the six has nothing in it
    const Section* data = image.section_of(kData + 0x17FF);
    CHECK(data && data->name == ".data" && data->rva == kData && data->size == 0x1800 && data->read && data->write && !data->execute);
    CHECK(image.section_of(kData + 0x1800) == nullptr);
    CHECK(image.executable(kPlain) && !image.writable(kPlain) && !image.executable(kRdata));
    CHECK(image.sections.front().name == ".code123" && image.sections.back().name == ".reloc");

    // the loader rounds the place of a section's data down to 512 bytes; bit 0 of the characteristics says that there are no relocations; no directories at all
    const Image rounded = loaded(patched(t, file, {{kSections + 20, kHeaders + 0x10}}));
    CHECK(std::equal(image.memory.begin() + kText, image.memory.end(), rounded.memory.begin() + kText, rounded.memory.end()));
    CHECK(!loaded(patched(t, file, {{0x96, 0x23, 1}})).relocatable);
    const Image bare = loaded(patched(t, file, {{kOptional + 108, 0}, {kOptional + 16, 0}}));
    CHECK(bare.sections.size() == 5 && bare.imports.empty() && bare.exports.empty() && bare.pointers.empty() && bare.unwind.empty());
    CHECK(bare.initializers.empty() && bare.entry == kNone && bare.tls_template == kNone);
}

TEST_CASE(loader_tables) {
    const Title t;
    const Image image = loaded(t.file());
    struct { uint64_t slot; const char *library, *name; } const imports[] = {
        {t.first_slots, "vcruntime140.dll", "__CxxFrameHandler3"}, {t.first_slots + 8, "vcruntime140.dll", "#23"},
        {t.first_slots + 16, "vcruntime140.dll", "__CxxFrameHandler4"}, {t.second_slots, "kernelx.dll", "__C_specific_handler"},
        {kData + 0x40, "late.dll", "Later"}, {kData + 0x48, "late.dll", "#9"}};
    CHECK_EQ(image.imports.size(), std::size(imports));
    for (size_t i = 0; i < std::min(image.imports.size(), std::size(imports)); ++i) {
        CHECK_EQ(image.imports[i].slot, imports[i].slot);
        CHECK_STR(image.imports[i].library.c_str(), imports[i].library);
        CHECK_STR(image.imports[i].name.c_str(), imports[i].name);
    }
    struct { uint64_t rva; const char* name; bool function; } const exports[] = {
        {kNone, "elsewhere=other.thing", false}, {kExported, "run", true}, {kData, "table", false}, {kPlain, "#8", true}};
    CHECK_EQ(image.exports.size(), std::size(exports));
    for (size_t i = 0; i < std::min(image.exports.size(), std::size(exports)); ++i) {
        CHECK_EQ(image.exports[i].rva, exports[i].rva);
        CHECK_STR(image.exports[i].name.c_str(), exports[i].name);
        CHECK_EQ(image.exports[i].function, exports[i].function);
    }
    std::vector<uint64_t> slots, targets;
    for (const PointerSlot& p : image.pointers) { slots.push_back(p.slot); targets.push_back(p.target); }
    check_list("slots", slots, {t.tls, t.tls + 8, t.tls + 16, t.tls + 24, kData + 0x08, kData + 0x10, kData + 0x28});
    check_list("targets", targets, {kData + 0x60, kData + 0x70, kData + 0x90, t.callbacks, kPlain, kData, kEnd - 1});
    CHECK_EQ(image.tls_template, uint64_t(kData + 0x60));
}

TEST_CASE(functions) {
    const Title t;
    const auto file = t.file();
    for (const bool swapped : {false, true}) {                             // two entries in the wrong order: the result is sorted
        auto f = file;
        if (swapped) std::swap_ranges(f.begin() + t.offset(kPdata + 24), f.begin() + t.offset(kPdata + 36), f.begin() + t.offset(kPdata + 36));
        const Image image = loaded(f);
        const std::map<uint64_t, uint64_t> parents = {{kPiece, kPlain}, {kCxx3Cold, kCxx3}, {kCxx3Colder, kCxx3}, {kInner3Cold, kInner3}, {kCxx4Cold, kCxx4}};
        CHECK_EQ(image.unwind.size(), t.functions.size());
        for (size_t i = 0; i < std::min(image.unwind.size(), t.functions.size()); ++i) {
            const UnwindFunction& u = image.unwind[i];
            CHECK(u.extent.begin == t.functions[i].begin && u.extent.end == t.functions[i].end);
            const auto parent = parents.find(u.extent.begin);
            CHECK_EQ(u.fragment, parent != parents.end());
            CHECK_EQ(u.parent, parent == parents.end() ? kNone : parent->second);
            CHECK_EQ(u.handler_data, uint64_t(t.unwinds.at(u.extent.begin == kPiece ? uint32_t(kPlain) : uint32_t(u.extent.begin))));
        }
    }
}

TEST_CASE(exception_tables) {
    const Title t;
    const auto file = t.file();
    const Image image = loaded(file);
    const std::vector<uint64_t> starts = {kCallback, kDestructor3, kFinally, kDestructor4, kPointed4, kBlock4};      // the callback, then what .pdata lacks
    check_list("starts", image.initializers, starts);
    check_list("resume points", resume_of(image), kResume);

    // the handler of kCxx4 known by its name instead
    const uint32_t handler = t.unwinds.at(kCxx4) + 4;
    check_list("resume points", resume_of(loaded(patched(t, file, {{handler, kThunk4}}))), kResume);
    // Nothing says what the handler of kCxx4 is when nobody else has it and its data makes no sense: it is left alone. Those of the other two dialects stay.
    const uint32_t others[] = {t.unwinds.at(kSmall4) + 4, t.unwinds.at(kSmall4b) + 8};
    const Image unknown = loaded(patched(t, file, {{t.func_info4, 0x9E, 1}, {others[0], kPointed4}, {others[1], kPointed4}}));
    check_list("resume points", resume_of(unknown),
               {kCxx3 + 0x20, kCxx3 + 0x28, kCxx3Cold + 8, kCatch3 + 0x18, kScopes + 0x30, kScopes + 0x38, kScopes2 + 0x10});

    // and the analysis takes them from there
    Program program;
    program.image = image;
    program.image.name = "title";
    CHECK(analyse(program));
    for (const std::string& p : program.problems) std::printf("    %s\n", p.c_str());
    for (const uint64_t rva : starts) CHECK(program.function_at(rva) != nullptr);
    const Function* f = program.function_at(kCxx3);
    CHECK(f != nullptr);
    for (const uint64_t rva : {kCxx3 + 0x20, kCxx3 + 0x28}) CHECK(f && std::count(f->resume.begin(), f->resume.end(), rva) == 1);
}

TEST_CASE(refused) {
    const Title t;
    const auto file = t.file();
    const uint32_t cold = t.unwinds.at(kCxx3Cold) + 8, scopes = t.unwinds.at(kScopes) + 16;        // the entry it is chained to; the number of __try blocks
    const uint32_t last = uint32_t(kPdata + (t.functions.size() - 1) * 12);
    const struct { Patch patch; const char* says; } cases[] = {
        {{0, 0x4D, 2}, "not a PE file"}, {{0x3C, 0xFFFFFFF0}, "not a PE file"}, {{0x84, 0x14C, 2}, "32-bit x86"}, {{0x84, 0xAA64, 2}, "x86-64 processors"},
        {{kOptional, 0x10B, 2}, "PE32+"}, {{0x86, 0x7000, 2}, "table of sections"}, {{0x86, 0, 2}, "no sections"}, {{kOptional + 32, 0x1001}, "power of two"},
        {{kOptional + 60, 0x7FFF0000}, "size of the headers"}, {{kOptional + 16, kData}, "entry point"}, {{kSections + 40 + 12, 0x1800}, "overlap"},
        {{kSections + 200 + 8, 0x2000}, "longer than the image"}, {{kSections + 200 + 20, 0x10000}, "data of a section"},

        {{kOptional + 112, 0x10000}, "exports is outside"}, {{t.exports + 28, 0x10000}, "exports is damaged"}, {{t.exports + 16, 70000}, "exports is damaged"},
        {{t.export_names, 0x10000}, "name of an export"}, {{t.export_functions, 0x10000}, "export is outside"}, {{t.exports + 20, 4}, "belongs to no function"},
        {{t.imports + 12, 0x10000}, "imported library"}, {{t.imports + 16, kEnd - 8}, "run out"}, {{t.imports, 0x10000}, "run out"},
        {{t.first_names + 4, 1}, "name of an import"}, {{t.imports + 36, t.first_slots}, "share a slot"}, {{t.delayed, 0}, "32 bits"},
        {{t.delayed + 4, 0x10000}, "imported library"}, {{kReloc + 4, 7}, "block of relocations"}, {{kReloc + 4, 0x1000}, "block of relocations"},
        {{kReloc + 8, 0x1008, 2}, "of a kind"}, {{kReloc, 0x100000}, "relocation is outside"}, {{t.callbacks, uint32_t(kBase) + kData}, "callback"},
        {{t.tls + 8, uint32_t(kBase)}, "thread-local"}, {{t.tls + 24, uint32_t(kBase) + kEnd}, "callbacks runs out"},

        {{kPdata + 4, 0x0F00}, "not about code"}, {{kPdata, kData}, "not about code"}, {{last + 4, kRdata + 1}, "not about code"},
        {{kPdata + 4, 0x1048}, "overlap"}, {{kPdata + 8, 0x10000}, "is outside the image"}, {{kPdata + 8, 0x10001}, "refers to one outside"},
        {{t.unwinds.at(kPlain), 3, 1}, "version 3"},
        {{kOptional + 112 + 28, 13}, ".pdata) is damaged"}, {{cold, kCxx3Cold}, "chained to itself"}, {{cold + 8, t.unwinds.at(kCxx3Cold)}, "does not end"},
        {{cold, kCxx3 + 4}, "that .pdata does not have"},

        {{scopes, 0x10000}, "run"}, {{scopes + 4, kPlain}, "outside its function"}, {{scopes + 8, kScopes + 1}, "outside its function"},
        {{scopes + 16, kPlain + 4}, "__except"}, {{scopes + 12, kData}, "no code"}, {{scopes + 12, kScopes + 4}, "middle of another"},
        {{scopes + 12, kCxx3Cold}, "middle of another"},

        {{t.func_info3, 0x19930523}, "known version"}, {{t.func_info3 + 4, 0x7FFFFFFF}, "FuncInfo is damaged"},
        {{t.func_info3 + 12, 0x10000}, "FuncInfo is damaged"}, {{t.states3, 9}, "states of a FuncInfo"}, {{t.states3 + 4, kCatch3 + 1}, "middle of another"},
        {{t.tries3 + 8, 4}, "try blocks of a FuncInfo"}, {{t.tries3 + 12, 0x10000}, "try blocks of a FuncInfo"},
        {{t.outer3 + 12, kCatch3 + 8}, "a catch block that"}, {{t.outer3 + 12, kDestructor3}, "a catch block that"},

        // these are errors because most functions with the same handler are sound
        {{t.func_info4, 0x9E, 1}, "known form"}, {{t.func_info4 + 6, 0x10000}, "states of a FuncInfo4"}, {{t.func_info4 + 14, 0x10000}, "pieces of a function"},
        {{t.states4 + 3, kData}, "no code"}, {{t.map4 + 2, 10, 1}, "map from code"}, {{t.map4 + 3, 0xFE, 1}, "map from code"},
        {{t.pieces4 + 1, kPlain}, "piece of another function"}, {{t.tries4 + 2, 10, 1}, "try blocks of a FuncInfo4"},
        {{t.tries4 + 4, 0x10000}, "catch blocks of a FuncInfo4"}, {{t.close4 + 1, 0x37, 1}, "form that is not known"},
        {{t.distant4 + 6, kPlain + 4}, "in another function"},
    };
    for (const auto& c : cases) {
        Image image;
        std::string error;
        const bool read = load(patched(t, file, {c.patch}), image, error);
        CHECK(!read && error.find(c.says) != std::string::npos);
        if (read || error.find(c.says) == std::string::npos)
            std::printf("    %x = %x: \"%s\", not \"%s\"\n", unsigned(c.patch.rva), unsigned(c.patch.value), error.c_str(), c.says);
    }
    // A function that begins in one section of code and ends in another, with data between them.
    Image image;
    std::string error;
    const uint32_t flags_of_pdata = kSections + 3 * 40 + 36;
    CHECK(load(patched(t, file, {{flags_of_pdata, 0x60000040}}), image, error));
    CHECK(!load(patched(t, file, {{flags_of_pdata, 0x60000040}, {last + 4, kPdata + 8}}), image, error));
    CHECK(error.find("not about code") != std::string::npos);
}

// What is true of every image that was read, damaged or not: whoever comes after uses these numbers without a look.
static bool sound(const Image& image) {
    const auto rising = [](const auto& list, const auto& key) {
        for (size_t i = 1; i < list.size(); ++i) if (!(key(list[i - 1]) < key(list[i]))) return false;
        return true;
    };
    const auto function_at = [&](uint64_t rva) {
        const auto u = std::lower_bound(image.unwind.begin(), image.unwind.end(), rva, [](const UnwindFunction& a, uint64_t b) { return a.extent.begin < b; });
        return u != image.unwind.end() && u->extent.begin == rva && !u->fragment;
    };
    bool good = rising(image.sections, [](const Section& s) { return s.rva; }) && rising(image.imports, [](const Import& i) { return i.slot; })
             && rising(image.pointers, [](const PointerSlot& p) { return p.slot; })
             && rising(image.unwind, [](const UnwindFunction& u) { return u.extent.begin; })
             && rising(image.resume_points, [](const ResumePoint& r) { return r.rva; });
    for (const Section& s : image.sections) good = good && image.inside(s.rva, s.size);
    for (const Import& i : image.imports) good = good && image.inside(i.slot, 8);
    for (const Export& e : image.exports) good = good && (e.rva == kNone ? !e.function : image.inside(e.rva) && e.function == image.executable(e.rva));
    for (const PointerSlot& p : image.pointers) good = good && image.inside(p.slot, 8) && image.inside(p.target);
    for (const UnwindFunction& u : image.unwind) {
        const Section* code = image.section_of(u.extent.begin);
        good = good && u.extent.begin < u.extent.end && code && code->execute && u.extent.end <= code->rva + code->size;
        good = good && image.inside(u.handler_data, 4) && u.fragment == (u.parent != kNone) && (!u.fragment || function_at(u.parent));
    }
    for (const ResumePoint& r : image.resume_points) good = good && image.executable(r.rva);
    for (const uint64_t rva : image.initializers) good = good && image.executable(rva);
    return good && (image.entry == kNone || image.executable(image.entry)) && (image.tls_template == kNone || image.inside(image.tls_template));
}

TEST_CASE(damaged_files) {
    const Title t;
    const auto file = t.file();
    int tried = 0, read = 0, broken = 0, silent = 0, cut = 0;
    const auto attempt = [&](const std::vector<uint8_t>& f) {
        Image image;
        std::string error;
        ++tried;
        if (load(f, image, error)) { ++read; broken += !sound(image); } else silent += error.empty();
    };
    for (size_t bytes = 0; bytes < file.size(); bytes += bytes < 0x300 ? 1 : 97) {
        Image image;
        std::string error;
        cut += load(std::vector<uint8_t>(file.begin(), file.begin() + bytes), image, error);
    }
    CHECK_EQ(cut, 0);                                                      // every section needs all of its data
    const size_t code = t.offset(kText), tables = t.offset(kRdata);
    for (size_t at = 0; at < file.size(); ++at) {                          // every byte: all ones, another sign, one more
        auto f = file;
        const uint8_t old = file[at];
        for (const uint8_t v : {uint8_t(0xFF), uint8_t(old ^ 0x80), uint8_t(old + 1)}) { f[at] = v; attempt(f); if (at >= code && at < tables) break; }
    }
    std::mt19937 random(11);
    for (int i = 0; i < 10000; ++i) {
        auto f = file;
        for (int k = 1 + random() % 5; k; --k) {
            size_t at = random() % file.size();
            if (random() % 4) at = random() % 2 ? tables + random() % (t.next - kRdata) : t.offset(kPdata) + random() % (t.functions.size() * 12);
            const uint32_t value = random() % 3 ? uint32_t(random()) : uint32_t(random() % 0x8000);
            std::memcpy(f.data() + at, &value, std::min<size_t>(random() % 2 ? 4 : 1, file.size() - at));
        }
        attempt(f);
    }
    CHECK_EQ(broken, 0);
    CHECK_EQ(silent, 0);
    CHECK(read > 0 && read < tried);
    std::printf("  %d damaged files, %d still read\n", tried, read);
}

#if defined(_WIN32) && defined(_M_X64)
// This program: as the file has it, and as Windows loaded it.
static uint64_t g_reached[4];
static volatile int g_after = 0;
__attribute__((noinline)) static void reached(int i) { g_reached[i] = reinterpret_cast<uint64_t>(__builtin_return_address(0)); }
__attribute__((noinline)) static void throws(int what) { if (what) throw what; }
__attribute__((noinline)) static void catches(int what) {
    try { throws(what); } catch (int) { reached(0); }
    reached(1);                                                            // comes right behind the place where the function goes on
    g_after = 1;                                                           // so that the call is not a jump
}
__attribute__((noinline)) static void excepts() {
    __try { RaiseException(0xE0000001, 0, 0, nullptr); } __except (EXCEPTION_EXECUTE_HANDLER) { reached(2); }
    g_after = 2;
}

TEST_CASE(this_program) {
    const auto base = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));
    char path[1024];
    CHECK(GetModuleFileNameA(nullptr, path, sizeof path) < sizeof path);
    Image image;
    std::string error;
    CHECK(read_image(path, false, image, error));
    CHECK_STR(error.c_str(), "");
    CHECK(sound(image) && image.unwind.size() > 50 && !image.imports.empty() && !image.pointers.empty());

    int wrong = 0;
    for (const UnwindFunction& u : image.unwind) {
        DWORD64 found_base = 0;
        const auto* entry = RtlLookupFunctionEntry(base + u.extent.begin, &found_base, nullptr);
        wrong += !entry || found_base != base || entry->BeginAddress != u.extent.begin || entry->EndAddress != u.extent.end;
    }
    CHECK_EQ(wrong, 0);
    for (const Import& i : image.imports) {                                // what Windows put in the slot is what the name stands for
        const HMODULE library = LoadLibraryA(i.library.c_str());
        const char* name = i.name[0] == '#' ? MAKEINTRESOURCEA(std::atoi(i.name.c_str() + 1)) : i.name.c_str();
        const FARPROC function = library ? GetProcAddress(library, name) : nullptr;
        const bool same = function && *reinterpret_cast<const uint64_t*>(base + i.slot) == reinterpret_cast<uint64_t>(function);
        if (!same) { ++wrong; std::printf("    %s!%s is not in its slot\n", i.library.c_str(), i.name.c_str()); }
    }
    CHECK_EQ(wrong, 0);
    size_t fixed = 0, other = 0;
    for (const PointerSlot& p : image.pointers)
        if (!image.writable(p.slot)) { ++fixed; other += *reinterpret_cast<const uint64_t*>(base + p.slot) != base + p.target; }
    CHECK(fixed > 0 && other <= 10);                                       // Windows writes over the few pointers of Control Flow Guard

    catches(5);
    excepts();
    const auto function_of = [&](uint64_t rva) {
        for (const UnwindFunction& u : image.unwind) if (rva >= u.extent.begin && rva < u.extent.end) return u.fragment ? u.parent : u.extent.begin;
        return kNone;
    };
    for (const int i : {1, 2}) {
        const uint64_t place = g_reached[i] - base;
        bool found = false;
        for (const ResumePoint& r : image.resume_points) found = found || (r.rva < place && place - r.rva <= 64 && function_of(r.rva) == function_of(place));
        CHECK(found);
    }
    CHECK(function_of(g_reached[0] - base) != function_of(g_reached[1] - base));                          // the catch block is a function
    std::printf("  %zu functions, %zu imports, %zu pointers (%zu others), %zu resume points, %zu starts\n", image.unwind.size(), image.imports.size(),
                image.pointers.size(), other, image.resume_points.size(), image.initializers.size());
}
#endif

TEST_MAIN_BEGIN
    RUN(sections);
    RUN(loader_tables);
    RUN(functions);
    RUN(exception_tables);
    RUN(refused);
    RUN(damaged_files);
#if defined(_WIN32) && defined(_M_X64)
    RUN(this_program);
#endif
TEST_MAIN_END
