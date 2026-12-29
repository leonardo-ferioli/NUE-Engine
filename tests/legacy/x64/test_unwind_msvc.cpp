// Microsoft's exceptions over recompiled code (src/legacy/x64/runtime/unwind_msvc.hpp). Each case makes a title in memory: a PE header, .pdata, unwind codes,
// the tables of the compiler's versions 3 and 4 or a list of __try blocks, what is thrown; and guest functions in the shape the recompiler gives them. What a
// case checks is who catches, in which order destructors run, and what the registers are afterwards. On Windows the unwinder is also compared with the
// system's own over the system's own code.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "nue_test.h"
#include "support/host.hpp"

#include "../../../src/legacy/x64/runtime/unwind_msvc.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

namespace x64 = nue::legacy::x64;
namespace msvc = nue::legacy::x64::msvc;
using enum nue::legacy::x64::Register;
using nue::x64test::Trap;

// ---------------------------------------------------------------------------------------------------- what happened, in order
static std::string g_said;
static void say(const std::string& text) { g_said += (g_said.empty() ? "" : " ") + text; }
static std::string said() { return std::exchange(g_said, std::string()); }
#define CHECK_TEXT(text, expected) do { const std::string text_ = (text); CHECK_STR(text_.c_str(), expected); } while (0)       // CHECK_STR keeps a pointer

// ---------------------------------------------------------------------------------------------------- a title in memory
constexpr uint32_t kImageBytes = 0x10000, kCode = 0x1000, kPdata = 0x4000, kHandler = 0x5000, kData = 0x6000, kSlot = 0x100, kMaxFunctions = 40;
constexpr uint64_t kStart = ~uint64_t(0);
alignas(4096) static uint8_t g_image[kImageBytes];
alignas(4096) static uint8_t g_types[0x1000];                 // the layer's own types
static uint64_t image() { return reinterpret_cast<uint64_t>(g_image); }
static uint32_t place(uint32_t function, uint32_t k) { return function + 0x80 + 8 * k; }           // the return addresses of its calls, and where it goes on

struct As { const char* type; uint32_t properties = 0; int32_t member = 0; uint32_t bytes = 8, copy = 0; int32_t table = -1, in_table = 0; };
enum : uint32_t { kSimple = 1, kByReferenceOnly = 2, kVirtualBase = 4, kBadAlloc = 16 };           // of what is thrown
enum : uint32_t { kConst = 1, kReference = 8, kOnlyCxx = 0x40, kOldBadAlloc = 0x80 };              // of a catch

class Data {                                                   // tables, one after the other
public:
    Data(uint8_t* base, uint32_t from, uint32_t end) : base_(base), at_(from), end_(end) {}
    uint32_t put(const void* bytes, size_t n) {
        const uint32_t rva = (at_ + 7) & ~7u;
        CHECK(rva + n <= end_);
        if (n) std::memcpy(base_ + rva, bytes, n);
        at_ = rva + uint32_t(n);
        return rva;
    }
    uint32_t words(const std::vector<uint32_t>& w) { return put(w.data(), w.size() * 4); }
    uint32_t type(const std::string& name) {                   // a new one every time: types are the same by name
        if (name.empty()) return 0;
        const std::string all = std::string(16, '\0') + name;
        return put(all.c_str(), all.size() + 1);
    }
    uint32_t thrown(uint32_t attributes, uint32_t destructor, const std::vector<As>& list) {
        std::vector<uint32_t> all = {uint32_t(list.size())};
        for (const As& a : list)
            all.push_back(words({a.properties, type(a.type), uint32_t(a.member), uint32_t(a.table), uint32_t(a.in_table), a.bytes, a.copy}));
        return words({attributes, destructor, 0, words(all)});
    }
private:
    uint8_t* base_;
    uint32_t at_, end_;
};

struct Step { enum Kind { Push, Allocate, SetFrame, Save, SaveVector } kind; unsigned reg = 0; uint32_t value = 0; };       // of a prologue: 4 bytes long
using Body = std::function<void(X64Context&, uint64_t)>;
struct Made {
    std::vector<Step> steps;
    Body body;
    std::vector<uint64_t> resume;
    bool block = false, old_shape = false;
    uint32_t parent = 0, flags = 0;                            // parent: this is another piece of that function
    std::vector<uint32_t> data;                                // the handler's
};
struct State { int next; uint32_t function = 0, kind = 3; int32_t object = 0; };
struct Catch { uint32_t adjectives, type; int32_t object; uint32_t block, place; };
struct Try { int low, high, last; std::vector<Catch> catches; };
using Places = std::vector<std::pair<uint32_t, int>>;          // from this address on, this state

static void number(std::vector<uint8_t>& out, uint32_t v) {     // of version 4
    const int bytes = v < 1u << 7 ? 1 : v < 1u << 14 ? 2 : v < 1u << 21 ? 3 : v < 1u << 28 ? 4 : 5;
    uint64_t all = bytes == 5 ? uint64_t(v) << 8 | 15 : uint64_t(v) << bytes | ((1u << (bytes - 1)) - 1);
    for (int i = 0; i < bytes; ++i, all >>= 8) out.push_back(uint8_t(all));
}
static void word(std::vector<uint8_t>& out, uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> 8 * i)); }

class Title : public Data {
public:
    explicit Title(int version = 3) : Data(g_image, kData, kImageBytes), version_(version) { std::memset(g_image, 0, sizeof g_image); }

    uint32_t add(std::vector<Step> steps, Body body, const std::vector<uint32_t>& resume = {}) {
        const uint32_t rva = kCode + kSlot * uint32_t(functions.size());
        CHECK(functions.size() < kMaxFunctions);
        Made f;
        f.steps = std::move(steps);
        f.body = std::move(body);
        for (const uint32_t k : resume) f.resume.push_back(place(rva, k));
        functions.push_back(std::move(f));
        return rva;
    }
    uint32_t block(Body body, const std::vector<uint32_t>& resume = {}) {         // a catch block keeps the address of its function's frame
        const uint32_t rva = add({{Step::Push, RBP}, {Step::Allocate, 0, 0x20}}, std::move(body), resume);
        of(rva).block = true;
        return rva;
    }
    uint32_t says(const char* text) { return add({}, [text](X64Context&, uint64_t) { say(text); }); }
    uint32_t piece(uint32_t function) { const uint32_t rva = add({}, {}); of(rva).parent = function; return rva; }
    Made& of(uint32_t rva) { return functions[(rva - kCode) / kSlot]; }

    void handler(uint32_t function, std::vector<uint32_t> data) { of(function).flags = 3; of(function).data = std::move(data); }
    void cxx(uint32_t f, const std::vector<State>& states, const std::vector<Try>& tries, Places places, uint32_t flags = 0) {
        places.push_back({f, -1});
        if (version_ == 3) return cxx3(f, states, tries, std::move(places), flags);
        cxx4(f, states, tries, places, flags);
        for (const Try& t : tries) for (const Catch& k : t.catches) if (of(k.block).data.empty()) cxx4(k.block, {}, {}, {}, 0);
    }

    void start() {
        const auto set = [](uint32_t at, uint32_t v) { std::memcpy(g_image + at, &v, 4); };
        g_image[0] = 'M'; g_image[1] = 'Z';
        set(0x3C, 0x80); set(0x80, 0x4550); set(0x84, 0x8664); set(0x98, 0x20B); set(0x80 + 80, kImageBytes); set(0x80 + 132, 16); set(0x80 + 160, kPdata);
        std::vector<uint32_t> pdata, unwind;
        count_ = 0;
        for (uint32_t i = 0; i < functions.size(); ++i) {
            const uint32_t rva = kCode + kSlot * i;
            unwind.push_back(functions[i].parent ? chained(functions[i].parent, unwind) : unwind_info(functions[i]));
            pdata.insert(pdata.end(), {rva, rva + kSlot, unwind.back()});
            if (!functions[i].parent) entries_[count_++] = {rva, entry(i)};
        }
        std::memcpy(g_image + kPdata, pdata.data(), pdata.size() * 4);
        set(0x80 + 164, uint32_t(pdata.size() * 4));
        base_ = image();
        x64::remove_image(base_);
        CHECK(x64::add_image("title.exe", base_, kImageBytes, entries_, count_));
        x64_register(module_);
        now = this;
    }
    void run(uint32_t function) {                              // as a thread
        start();
        nue::x64test::Guest guest(x64::Abi::Win64);
        guest.c.r[RBX] = 0x55;
        const uint64_t top = guest.c.r[RSP];
        x64_start_guest(guest.c, base_ + function, nullptr, 0);
        CHECK_EQ(guest.c.r[RSP], top);
        CHECK_EQ(guest.c.r[RBX], 0x55);
        CHECK(!guest.c.calls && !x64_current_exception(guest.c));
    }
    std::string run_out(uint32_t function) {                   // when nobody catches
        start();
        nue::x64test::Guest guest(x64::Abi::Win64);
        std::string why = "it came back";
        try { x64_start_guest(guest.c, base_ + function, nullptr, 0); } catch (const Trap& t) { why = t.why; }
        CHECK(!guest.c.calls);
        return why;
    }

    // What a guest function does. `at`: the return address.
    void call(X64Context& c, uint32_t at, uint32_t function) const { x64_push64(c, image() + at); x64_call(c, image() + function); }
    static void raise(X64Context& c, uint32_t at, uint64_t object, uint32_t info) {
        x64_push64(c, image() + at);
        x64_cxx_throw(c, object, info ? image() + info : 0);
    }
    static void raise_code(X64Context& c, uint32_t at, uint32_t code, uint32_t flags = 0, std::vector<uint64_t> words = {}) {
        x64_push64(c, image() + at);
        x64_raise(c, code, flags, uint32_t(words.size()), words.data());
        c.r[RSP] += 8;
    }
    void go_on(X64Context& c, uint32_t at) const { c.r[RAX] = version_ == 4 ? 0 : image() + at; }           // the end of a catch block

    using Data::put;
    uint32_t put(const std::vector<uint8_t>& bytes) { return put(bytes.data(), bytes.size()); }
    std::vector<Made> functions;
    static inline const Title* now = nullptr;

private:
    static X64Function* entry(uint32_t index);

    static uint32_t codes(const Made& f, std::vector<uint8_t>& out) {                              // the last instruction first
        const size_t before = out.size();
        for (size_t i = f.steps.size(); i-- > 0;) {
            const Step& s = f.steps[i];
            const auto code = [&](uint32_t operation, uint32_t info) { out.push_back(uint8_t(4 * (i + 1))); out.push_back(uint8_t(operation | info << 4)); };
            const auto more = [&](uint32_t v) { out.push_back(uint8_t(v)); out.push_back(uint8_t(v >> 8)); };
            switch (s.kind) {
            case Step::Push: code(0, s.reg); break;
            case Step::Allocate: if (s.value <= 128) code(2, (s.value - 8) / 8); else { code(1, 0); more(s.value / 8); } break;
            case Step::SetFrame: code(3, 0); break;
            case Step::Save: code(4, s.reg); more(s.value / 8); break;
            case Step::SaveVector: code(8, s.reg); more(s.value / 16); break;
            }
        }
        return uint32_t(out.size() - before) / 2;
    }
    uint32_t unwind_info(const Made& f) {
        std::vector<uint8_t> out = {uint8_t(1 | f.flags << 3), uint8_t(4 * f.steps.size()), 0, 0};
        for (const Step& s : f.steps) if (s.kind == Step::SetFrame) out[3] = uint8_t(s.reg | s.value / 16 << 4);
        const uint32_t count = codes(f, out);
        out[2] = uint8_t(count);
        if (count & 1) out.insert(out.end(), {0, 0});
        if (f.flags) word(out, kHandler);
        for (const uint32_t w : f.data) word(out, w);
        return put(out.data(), out.size());
    }
    uint32_t chained(uint32_t parent, const std::vector<uint32_t>& unwind) {
        std::vector<uint8_t> out = {1 | 4 << 3, 0, 0, 0};
        word(out, parent); word(out, parent + kSlot); word(out, unwind[(parent - kCode) / kSlot]);
        return put(out.data(), out.size());
    }

    void cxx3(uint32_t f, const std::vector<State>& states, const std::vector<Try>& tries, Places places, uint32_t flags) {
        std::vector<uint32_t> list, tries_list, places_list;
        for (const State& s : states) list.insert(list.end(), {uint32_t(s.next), s.function});
        for (const Try& t : tries) {
            std::vector<uint32_t> catches;
            for (const Catch& k : t.catches) {
                catches.insert(catches.end(), {k.adjectives, k.type, uint32_t(k.object), k.block, 0x38});
                places.push_back({k.block, t.high + 1});
            }
            tries_list.insert(tries_list.end(), {uint32_t(t.low), uint32_t(t.high), uint32_t(t.last), uint32_t(t.catches.size()), words(catches)});
        }
        std::sort(places.begin(), places.end());
        for (const auto& [from, state] : places) places_list.insert(places_list.end(), {from, uint32_t(state)});
        const uint32_t info = words({0x19930522, uint32_t(states.size()), words(list), uint32_t(tries.size()), words(tries_list), uint32_t(places.size()),
                                     words(places_list), 0, 0, flags});
        handler(f, {info});
        for (const Try& t : tries) for (const Catch& k : t.catches) handler(k.block, {info});
    }

    uint32_t places4(uint32_t begin, Places places) {
        std::sort(places.begin(), places.end());
        std::vector<uint8_t> out;
        uint32_t from = begin, count = 0;
        for (const auto& [at, state] : places) count += at >= begin && at < begin + kSlot;
        number(out, count);
        for (const auto& [at, state] : places) {
            if (at < begin || at >= begin + kSlot) continue;
            number(out, at - from);
            number(out, uint32_t(state + 1));
            from = at;
        }
        return put(out);
    }
    void cxx4(uint32_t f, const std::vector<State>& states, const std::vector<Try>& tries, const Places& places, uint32_t flags) {
        std::vector<uint8_t> info = {uint8_t((of(f).block ? 1 : 0) | (states.empty() ? 0 : 8) | (tries.empty() ? 0 : 16) | (flags & 1 ? 0x20 : 0) |
                                             (flags & 4 ? 0x40 : 0))};
        if (!states.empty()) {
            std::vector<uint8_t> out;
            std::vector<uint32_t> starts;
            number(out, uint32_t(states.size()));
            const uint32_t first = uint32_t(out.size());
            for (const State& s : states) {
                const uint32_t here = uint32_t(out.size()), kind = s.function ? s.kind : 0;
                starts.push_back(here);
                number(out, (s.next < 0 ? here - first + 1 : here - starts[size_t(s.next)]) << 2 | kind);
                if (kind) word(out, s.function);
                if (kind == 1 || kind == 2) number(out, uint32_t(s.object));
            }
            word(info, put(out));
        }
        if (!tries.empty()) {
            std::vector<uint8_t> out;
            number(out, uint32_t(tries.size()));
            for (const Try& t : tries) {
                std::vector<uint8_t> list;
                number(list, uint32_t(t.catches.size()));
                for (const Catch& k : t.catches) {
                    const bool as_rva = k.adjectives == 0;     // both forms are met
                    list.push_back(uint8_t((k.adjectives ? 1 : 0) | (k.type ? 2 : 0) | (k.object ? 4 : 0) | (as_rva ? 8 : 0) | 1 << 4));
                    if (k.adjectives) number(list, k.adjectives);
                    if (k.type) word(list, k.type);
                    if (k.object) number(list, uint32_t(k.object));
                    word(list, k.block);
                    if (as_rva) word(list, k.place); else number(list, k.place - f);
                }
                number(out, uint32_t(t.low)); number(out, uint32_t(t.high)); number(out, uint32_t(t.last));
                word(out, put(list));
            }
            word(info, put(out));
        }
        std::vector<uint32_t> pieces = {f};
        for (uint32_t i = 0; i < functions.size(); ++i) if (functions[i].parent == f) pieces.push_back(kCode + kSlot * i);
        if (pieces.size() > 1) {
            info[0] |= 2;
            std::vector<uint8_t> out;
            number(out, uint32_t(pieces.size()));
            for (const uint32_t p : pieces) { word(out, p); word(out, places4(p, places)); }
            word(info, put(out));
        } else word(info, places4(f, places));
        if (of(f).block) number(info, 0x38);
        handler(f, {put(info)});
    }

    int version_;
    static inline X64Entry entries_[kMaxFunctions];
    static inline uint32_t count_ = 0;
    static inline uint64_t base_ = 0;
    static inline const X64Module module_ = {entries_, &count_, &base_, "title.exe"};
};

// ---------------------------------------------------------------------------------------------------- guest functions
static void enter(const Made& f, X64Context& c) {
    if (f.block) x64_store_plain<uint64_t>(c.r[RSP] + 16, c.r[RDX]);
    for (const Step& s : f.steps) switch (s.kind) {
        case Step::Push: x64_push64(c, c.r[s.reg]); break;
        case Step::Allocate: c.r[RSP] -= s.value; break;
        case Step::SetFrame: c.r[s.reg] = c.r[RSP] + s.value; break;
        case Step::Save: x64_store_plain<uint64_t>(c.r[RSP] + s.value, c.r[s.reg]); break;
        case Step::SaveVector: x64_vstore(c.r[RSP] + s.value, c.v[s.reg], 16); break;
    }
}
static void leave(const Made& f, X64Context& c) {
    for (size_t i = f.steps.size(); i-- > 0;) {
        const Step& s = f.steps[i];
        switch (s.kind) {
        case Step::Push: c.r[s.reg] = x64_pop64(c); break;
        case Step::Allocate: c.r[RSP] += s.value; break;
        case Step::SetFrame: c.r[RSP] = c.r[s.reg] - s.value; break;
        case Step::Save: c.r[s.reg] = x64_load_plain<uint64_t>(c.r[RSP] + s.value); break;
        case Step::SaveVector: x64_vload(c.v[s.reg], c.r[RSP] + s.value, 16); break;
        }
    }
    c.r[RSP] += 8;
}
template <size_t N> static X64_FUNC(guest) {                    // what recomp/emit_function.cpp writes, with the body and the frame of the case
    const Made& f = Title::now->functions[N];
    if (f.resume.empty()) { enter(f, c); f.body(c, kStart); leave(f, c); return; }
    const uint64_t entry_rsp = c.r[RSP];
    for (uint64_t at = kStart;;) try {
        if (at == 0) at = x64_land(c, entry_rsp) - image();
        if (at == kStart) enter(f, c);
        else if (std::find(f.resume.begin(), f.resume.end(), at) == f.resume.end()) x64_trap(c, image() + at, "execution cannot go on here");
        f.body(c, at);
        leave(f, c);
        return;
    } catch (const X64Resume& r) {
        if (r.frame > entry_rsp) throw;
        at = r.target || f.old_shape ? r.target - image() : 0;
    }
}
template <size_t... N> static constexpr std::array<X64Function*, sizeof...(N)> guests(std::index_sequence<N...>) { return {&guest<N>...}; }
X64Function* Title::entry(uint32_t index) { static constexpr auto kAll = guests(std::make_index_sequence<kMaxFunctions>()); return kAll[index]; }

static const std::vector<Step> kPlain = {{Step::Push, RBX}, {Step::Allocate, 0, 0x60}};           // objects go at 0x20 and above, what a catch gets at 0x40
static uint64_t word_at(uint64_t address) { return x64_load_plain<uint64_t>(address); }

// ---------------------------------------------------------------------------------------------------- C++
TEST_CASE(order) {
    for (const int version : {3, 4}) for (const bool old_shape : {false, true}) {
        Title t(version);
        uint32_t f = 0, g = 0, info = 0;
        uint64_t object = 0;
        g = t.add(kPlain, [&](X64Context& c, uint64_t) { object = c.r[RSP] + 0x20; t.raise(c, place(g, 1), object, info); });
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) {
            c.r[RBX] = 1;
            if (at == kStart) { t.call(c, place(f, 1), g); say("came back"); }
            say("after");
        }, {3});
        t.of(f).old_shape = old_shape;                          // without a host function between, x64_land is not needed
        const uint32_t caught = t.block([&](X64Context& c, uint64_t) {
            CHECK_EQ(word_at(c.r[RDX] + 0x40), object + 8);      // a reference to the base
            const X64Caught* now = x64_current_exception(c);
            CHECK(now && now->object == object && now->code == 0xE06D7363 && now->image == image() && now->throw_info == image() + info);
            say("caught");
            t.go_on(c, place(f, 3));
        });
        info = t.thrown(0, t.add({}, [&](X64Context& c, uint64_t) { CHECK_EQ(c.r[RCX], object); say("~x"); }), {{".?AVProblem@@"}, {".?AVBase@@", 0, 8}});
        t.cxx(g, {{-1, t.says("~g0")}, {0, t.says("~g1")}}, {}, {{place(g, 1), 1}});
        t.cxx(f, {{-1}, {0, t.says("~f1")}, {-1}}, {{0, 1, 2, {{kReference, t.type(".?AVBase@@"), 0x40, caught, place(f, 3)}}}}, {{place(f, 1), 1}});
        t.run(f);
        CHECK_TEXT(said(), "~g1 ~g0 ~f1 caught ~x after");
    }
}

TEST_CASE(registers) {
    for (const int version : {3, 4}) {
        Title t(version);
        uint32_t f = 0, g = 0, h = 0, info = 0;
        X64Context before;
        const auto kept = [](unsigned r) { return r == RBX || r == RBP || r == RSI || r == RDI || r >= R12; };
        const auto fill = [&](X64Context& c, uint64_t with, bool frame_pointer) {
            for (unsigned r = 0; r < 16; ++r) if (kept(r) && (r != RBP || frame_pointer)) c.r[r] = with * (r + 1);
            for (unsigned x = 6; x < 16; ++x) { c.v[x].q[0] = with * (x + 100); c.v[x].q[1] = with * (x + 200); }
        };
        // Each function changes what it saved, no more.
        h = t.add({{Step::Push, RDI}, {Step::Push, RSI}, {Step::Push, RBP}, {Step::Allocate, 0, 0x1000}, {Step::Save, RBX, 0x100},
                   {Step::Save, R14, 0xFF8}, {Step::SaveVector, 6, 0x30}, {Step::SaveVector, 15, 0xFE0}}, [&](X64Context& c, uint64_t) {
            c.r[RDI] = c.r[RSI] = c.r[RBP] = c.r[RBX] = c.r[R14] = 0xBAD;
            c.v[6] = c.v[15] = V256{};
            x64_store_plain<uint32_t>(c.r[RSP] + 0x40, 1234);
            t.raise(c, place(h, 1), c.r[RSP] + 0x40, info);
        });
        g = t.add({{Step::Push, RBP}, {Step::Push, R15}, {Step::Allocate, 0, 0xA0}, {Step::SetFrame, RBP, 0x20}, {Step::Save, R12, 0x20},
                   {Step::Save, R13, 0x28}, {Step::Save, RDI, 0x30}, {Step::SaveVector, 7, 0x40}, {Step::SaveVector, 10, 0x50}}, [&](X64Context& c, uint64_t) {
            c.r[R12] = c.r[R13] = c.r[R15] = c.r[RDI] = 7;
            c.v[7] = c.v[10] = V256{};
            c.r[RSP] -= 0x240;                                  // alloca: only the frame pointer says where the frame is
            t.call(c, place(g, 1), h);
        });
        std::vector<Step> all;
        for (const unsigned r : {RBX, RBP, RSI, RDI, R12, R13, R14, R15}) all.push_back({Step::Push, r});
        all.push_back({Step::Allocate, 0, 0x80});
        f = t.add(all, [&](X64Context& c, uint64_t at) {
            if (at == kStart) {
                fill(c, 0x1111, true);
                before = c;
                t.call(c, place(f, 1), g);
            }
            for (unsigned r = 0; r < 16; ++r) if (kept(r) || r == RSP) CHECK_EQ(c.r[r], before.r[r]);
            for (unsigned x = 6; x < 16; ++x) CHECK(c.v[x].q[0] == before.v[x].q[0] && c.v[x].q[1] == before.v[x].q[1]);
            CHECK_EQ(x64_load_plain<uint32_t>(c.r[RSP] + 0x48), 1234);                             // an int, caught by value
            say("after");
        }, {2});
        const uint32_t caught = t.block([&](X64Context& c, uint64_t) {
            CHECK_EQ(c.r[RDX], before.r[RSP]);
            fill(c, 0xBAD, false);                              // the block's own changes are not the function's
            t.go_on(c, place(f, 2));
        });
        info = t.thrown(0, 0, {{".H", kSimple, 0, 4}});
        t.cxx(f, {{-1}, {-1}}, {{0, 0, 1, {{0, t.type(".H"), 0x48, caught, place(f, 2)}}}}, {{place(f, 1), 0}});
        t.run(f);
        CHECK_TEXT(said(), "after");
    }
}

// One function throws `as` and has two catches: `adjectives type`, then (...).
struct Met { bool yes = false; uint64_t offset = 0; };          // offset: of the object that a reference is to
static Met meet(uint32_t attributes, const std::vector<As>& as, uint32_t adjectives, const char* type) {
    Met met, again;
    for (const int version : {3, 4}) {
        Title t(version);
        uint32_t f = 0, info = 0;
        again = std::exchange(met, Met{});
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) { if (at == kStart) t.raise(c, place(f, 1), c.r[RSP] + 0x20, info); }, {3});
        const uint32_t yes = t.block([&](X64Context& c, uint64_t) {
            met.yes = true;
            if (adjectives & kReference) met.offset = word_at(c.r[RDX] + 0x40) - (c.r[RDX] + 0x20);
            t.go_on(c, place(f, 3));
        });
        const uint32_t no = t.block([&](X64Context& c, uint64_t) { t.go_on(c, place(f, 3)); });
        info = t.thrown(attributes, 0, as);
        t.cxx(f, {{-1}, {-1}}, {{0, 0, 1, {{adjectives, t.type(type), 0x40, yes, place(f, 3)}, {0, 0, 0, no, place(f, 3)}}}}, {{place(f, 1), 0}});
        t.run(f);
    }
    CHECK(met.yes == again.yes && met.offset == again.offset);  // both versions say the same
    return met;
}
TEST_CASE(matching) {
    const std::vector<As> problem = {{".?AVProblem@@"}, {".?AVBase@@", 0, 16}};
    Met m = meet(0, problem, kReference, ".?AVProblem@@");
    CHECK(m.yes && m.offset == 0);
    m = meet(0, problem, kReference, ".?AVBase@@");
    CHECK(m.yes && m.offset == 16);
    CHECK(!meet(0, problem, kReference, ".?AVOther@@").yes);
    CHECK(meet(0, problem, 0, "").yes);                         // catch (...)
    CHECK(!meet(0, {{".?AVProblem@@", kByReferenceOnly}}, 0, ".?AVProblem@@").yes);
    CHECK(meet(0, {{".?AVProblem@@", kByReferenceOnly}}, kReference, ".?AVProblem@@").yes);
    CHECK(!meet(kConst, {{".PEBD", kSimple}}, 0, ".PEBD").yes);                                    // const char*, by something that is not const
    CHECK(meet(kConst, {{".PEBD", kSimple}}, kConst, ".PEBD").yes);
    CHECK(meet(0, {{".?AVbad_alloc@std@@", kBadAlloc}}, kReference | kOldBadAlloc, ".?AVold_name@std@@").yes);
    CHECK(!meet(0, {{".?AVbad_alloc@std@@"}}, kReference | kOldBadAlloc, ".?AVold_name@std@@").yes);
}
TEST_CASE(objects) {
    const std::vector<As> pointer = {{".PEAVProblem@@", kSimple}, {".PEAVBase@@", kSimple, 24}, {".PEAX", kSimple}};
    struct Value { const char* type; uint64_t thrown, caught; };
    const Value values[] = {{".PEAVBase@@", 0x7000, 0x7018}, {".PEAVBase@@", 0, 0}, {".PEAX", 0x7000, 0x7000}, {".?AVSmall@@", 0x1234567890, 0x1234567890}};
    for (const int version : {3, 4}) for (const Value& value : values) {
        Title t(version);
        uint32_t f = 0, info = 0;
        uint64_t got = 1;
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) {
            if (at != kStart) return;
            x64_store_plain<uint64_t>(c.r[RSP] + 0x20, value.thrown);
            t.raise(c, place(f, 1), c.r[RSP] + 0x20, info);
        }, {3});
        const uint32_t caught = t.block([&](X64Context& c, uint64_t) { got = word_at(c.r[RDX] + 0x40); t.go_on(c, place(f, 3)); });
        info = t.thrown(0, 0, value.type[1] == 'P' ? pointer : std::vector<As>{{value.type}});
        t.cxx(f, {{-1}, {-1}}, {{0, 0, 1, {{0, t.type(value.type), 0x40, caught, place(f, 3)}}}}, {{place(f, 1), 0}});
        t.run(f);
        CHECK_EQ(got, value.caught);
    }

    // A copy constructor, and a base that only the object's own table finds.
    Title t(3);
    uint32_t f = 0, info = 0;
    uint64_t object = 0, frame = 0;
    const uint32_t bases = t.words({0, 40});
    f = t.add(kPlain, [&](X64Context& c, uint64_t at) {
        if (at != kStart) return;
        frame = c.r[RSP];
        object = frame + 0x20;
        x64_store_plain<uint64_t>(object + 8, image() + bases);
        t.raise(c, place(f, 1), object, info);
    }, {3});
    const uint32_t copy = t.add({}, [&](X64Context& c, uint64_t) {
        CHECK_EQ(c.r[RCX], frame + 0x50);
        CHECK_EQ(c.r[RDX], object + 8 + 40);
        CHECK_EQ(uint32_t(c.r[R8]), 1);                         // it makes the virtual bases
        say("copy");
    });
    const uint32_t caught = t.block([&](X64Context& c, uint64_t) { say("caught"); t.go_on(c, place(f, 3)); });
    info = t.thrown(0, t.says("~x"), {{".?AVBase@@", kVirtualBase, 0, 16, copy, 8, 4}});
    t.cxx(f, {{-1}, {0, t.says("~f1")}, {-1}}, {{0, 1, 2, {{0, t.type(".?AVBase@@"), 0x50, caught, place(f, 3)}}}}, {{place(f, 1), 1}});
    t.run(f);
    CHECK_TEXT(said(), "copy ~f1 caught ~x");            // the copy is made while everything still stands
}

// try { A a; try { g(); } catch (Problem&) { B b; throw or throw Y; } } catch (...) {}
TEST_CASE(out_of_a_catch_block) {
    for (const int version : {3, 4}) for (const bool again : {true, false}) {
        Title t(version);
        uint32_t f = 0, inner = 0, x = 0, y = 0;
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) {
            if (at == kStart) t.raise(c, place(f, 1), c.r[RSP] + 0x20, x);
            say(x64_current_exception(c) ? "still caught" : "after");
        }, {3});
        inner = t.block([&](X64Context& c, uint64_t) { say("inner"); t.raise(c, place(inner, 1), again ? 0 : c.r[RSP] + 0x10, again ? 0 : y); });
        const uint32_t outer = t.block([&](X64Context& c, uint64_t) { say("outer"); t.go_on(c, place(f, 3)); });
        x = t.thrown(0, t.says("~x"), {{".?AVProblem@@"}});
        y = t.thrown(0, t.says("~y"), {{".?AVOther@@"}});
        const uint32_t a = t.says("~a"), b = t.says("~b"), problem = t.type(".?AVProblem@@");
        const std::vector<Try> tries = {{2, 2, 4, {{kReference, problem, 0x40, inner, 0}}}, {0, 4, 5, {{0, 0, 0, outer, place(f, 3)}}}};
        if (version == 4) t.cxx(inner, {{-1, b}}, {}, {{place(inner, 1), 0}});                     // the block has states of its own
        Places places = {{place(f, 1), 2}};
        if (version == 3) places.push_back({place(inner, 1), 4});
        t.cxx(f, {{-1}, {0, a}, {1}, {1}, {3, version == 4 ? 0 : b}, {-1}}, tries, places);
        t.run(f);
        CHECK_TEXT(said(), again ? "inner ~b ~a outer ~x after" : "inner ~b ~x ~a outer ~y after");
    }
}

// try { throw X; } catch (Problem&) { try { throw; } catch (Problem&) {} ... }: X lives until the outer block ends
TEST_CASE(inside_a_catch_block) {
    for (const int version : {3, 4}) {
        Title t(version);
        uint32_t f = 0, first = 0, x = 0;
        uint64_t frame = 0;
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) {
            frame = c.r[RSP];
            if (at == kStart) t.raise(c, place(f, 1), frame + 0x20, x);
            say("after");
        }, {3});
        first = t.block([&](X64Context& c, uint64_t at) {
            if (at == kStart) { say("first"); t.raise(c, place(first, 1), 0, 0); }
            const X64Caught* now = x64_current_exception(c);
            CHECK(now && now->object == frame + 0x20);
            say("still");
            t.go_on(c, place(f, 3));
        }, {2});
        const uint32_t second = t.block([&](X64Context& c, uint64_t) {
            CHECK_EQ(c.r[RDX], frame);                          // the function's, not the outer block's
            CHECK_EQ(word_at(frame + 0x48), frame + 0x20);
            say("second");
            t.go_on(c, place(first, 2));
        });
        x = t.thrown(0, t.says("~x"), {{".?AVProblem@@"}});
        const uint32_t problem = t.type(".?AVProblem@@");
        const Catch to_first = {kReference, problem, 0x40, first, place(f, 3)}, to_second = {kReference, problem, 0x48, second, place(first, 2)};
        if (version == 4) {
            t.cxx(first, {{-1}, {-1}}, {{0, 0, 1, {to_second}}}, {{place(first, 1), 0}, {place(first, 2), -1}});
            t.cxx(f, {{-1}, {-1}}, {{0, 0, 1, {to_first}}}, {{place(f, 1), 0}});
        } else {
            t.cxx(f, {{-1}, {-1}, {1}, {1}}, {{2, 2, 3, {to_second}}, {0, 0, 3, {to_first}}}, {{place(f, 1), 0}, {place(first, 1), 2}, {place(first, 2), 1}});
        }
        t.run(f);
        CHECK_TEXT(said(), "first second still ~x after");
    }
}

// The title calls the host, the host calls the title, and something is thrown there: an object on the host's stack, of a type of the layer's own or of the
// title.
static uint32_t g_inner = 0;
static uint64_t g_info = 0;
static X64_FUNC(host_between) {
    struct Bye { ~Bye() { say("~host"); } } bye;
    const uint64_t arguments[5] = {1, 2, 3, 4, 5};
    x64_call_guest(c, image() + g_inner, arguments, 5);
    say("came back");
    c.r[RSP] += 8;
}
static X64_FUNC(host_that_throws) { uint64_t local[2] = {77, 88}; x64_cxx_throw(c, reinterpret_cast<uint64_t>(local), g_info); }
TEST_CASE(across_the_host) {
    Data own(g_types, 0x100, sizeof g_types);
    const uint32_t own_info = own.thrown(0, 0, {{".?AVlength_error@std@@", 0, 0, 16}, {".?AVexception@std@@", 0, 8, 8}});
    x64_host_types(reinterpret_cast<uint64_t>(g_types), sizeof g_types);
    const uint64_t between = x64::add_host(&host_between, "host_between"), throws = x64::add_host(&host_that_throws, "host_that_throws");
    for (const int version : {3, 4}) for (const bool of_the_layer : {false, true}) {
        Title t(version);
        uint32_t f = 0;
        g_inner = t.add(kPlain, [&](X64Context& c, uint64_t) {
            CHECK(c.r[RCX] == 1 && c.r[RDX] == 2 && c.r[R8] == 3 && c.r[R9] == 4 && word_at(c.r[RSP] + 0x60 + 8 + 0x28) == 5);
            c.r[RBX] = 99;
            x64_push64(c, image() + place(g_inner, 1));
            x64_call(c, throws);
        });
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) {
            if (at == kStart) { c.r[RBX] = 5; x64_push64(c, image() + place(f, 1)); x64_call(c, between); }
            CHECK_EQ(c.r[RBX], 5);
            say("after");
        }, {3});
        const uint32_t caught = t.block([&](X64Context& c, uint64_t) {
            CHECK_EQ(word_at(word_at(c.r[RDX] + 0x40)), 88);
            say("caught");
            t.go_on(c, place(f, 3));
        });
        const uint32_t gone = t.add({}, [&](X64Context& c, uint64_t) { CHECK_EQ(word_at(c.r[RCX]), 77); say("~x"); });
        const uint32_t info = t.thrown(0, gone, {{".?AVexception@std@@", 0, 8, 16}});
        g_info = of_the_layer ? reinterpret_cast<uint64_t>(g_types) + own_info : image() + info;
        t.cxx(g_inner, {{-1, t.says("~g0")}}, {}, {{place(g_inner, 1), 0}});
        t.cxx(f, {{-1}, {0, t.says("~f1")}, {-1}}, {{0, 1, 2, {{kReference, t.type(".?AVexception@std@@"), 0x40, caught, place(f, 3)}}}}, {{place(f, 1), 1}});
        t.run(f);
        CHECK_TEXT(said(), of_the_layer ? "~g0 ~host ~f1 caught after" : "~g0 ~host ~f1 caught ~x after");
    }
}

// A function whose cold part is elsewhere: .pdata chains it to the first one, and the call that throws is in there.
TEST_CASE(pieces) {
    for (const int version : {3, 4}) {
        Title t(version);
        uint32_t f = 0, cold = 0, info = 0;
        static uint64_t held;
        f = t.add({{Step::Push, RBX}, {Step::Allocate, 0, 0x60}}, [&](X64Context& c, uint64_t at) {
            if (at == kStart) { x64_store_plain<uint64_t>(c.r[RSP] + 0x30, reinterpret_cast<uint64_t>(&held)); t.raise(c, cold + 0x20, c.r[RSP] + 0x20, info); }
            say("after");
        }, {3});
        cold = t.piece(f);
        const uint32_t caught = t.block([&](X64Context& c, uint64_t) { say("caught"); t.go_on(c, place(f, 3)); });
        const uint32_t object = t.add({}, [&](X64Context& c, uint64_t) { say(c.r[version == 4 ? RCX : RDX] == held ? "~object" : "?"); });
        const uint64_t address = reinterpret_cast<uint64_t>(&held);
        const uint32_t pointer = t.add({}, [&](X64Context& c, uint64_t) { say(version == 3 || c.r[RCX] == address ? "~pointer" : "?"); });
        info = t.thrown(0, 0, {{".?AVProblem@@"}});
        // Version 4 calls destructors itself: of an object in the frame, or of one that the frame points to.
        t.cxx(f, {{-1}, {0, object, 1, 0x28}, {1, pointer, 2, 0x30}, {-1}}, {{0, 2, 3, {{0, 0, 0, caught, place(f, 3)}}}},
              {{cold + 0x18, 2}, {cold + 0x28, -1}});
        t.start();
        nue::x64test::Guest guest(x64::Abi::Win64);
        held = guest.c.r[RSP] - 0x20 - 8 - 8 - 0x60 + (version == 4 ? 0x28 : 0);                   // the frame, below the first call's room and return address
        x64_start_guest(guest.c, image() + f, nullptr, 0);
        CHECK_TEXT(said(), "~pointer ~object caught after");
    }
}

// ---------------------------------------------------------------------------------------------------- nobody catches
static std::string g_fatal;
struct Stopped {};
static void stopped(const char* text) { g_fatal = text; throw Stopped{}; }
static bool has(const std::string& text, const char* part) {
    const bool there = text.find(part) != std::string::npos;
    if (!there) std::printf("  \"%s\" is not in \"%s\"\n", part, text.c_str());
    return there;
}
TEST_CASE(uncaught) {
    for (const int version : {3, 4}) {
        Title t(version);
        uint32_t f = 0, g = 0, bad = 0, again = 0, info = 0;
        g = t.add(kPlain, [&](X64Context& c, uint64_t) { t.raise(c, place(g, 1), c.r[RSP] + 0x20, info); });
        f = t.add(kPlain, [&](X64Context& c, uint64_t) { t.call(c, place(f, 1), g); });
        info = t.thrown(0, 0, {{".?AV?$Problem@H@title@@"}});
        CHECK(has(t.run_out(f), "title::Problem<int>: nobody catches it; thrown at title.exe+"));
        t.cxx(f, {}, {}, {}, 4);
        CHECK(has(t.run_out(f), "declared noexcept"));
        again = t.add(kPlain, [&](X64Context& c, uint64_t) { t.raise(c, place(again, 1), 0, 0); });
        CHECK(has(t.run_out(again), "no exception being handled"));

        // The destructor of f throws while the exception goes through f.
        Title u(version);
        uint32_t top = 0;
        bad = u.add(kPlain, [&](X64Context& c, uint64_t) { u.raise(c, place(bad, 1), c.r[RSP] + 0x20, info); });
        f = u.add(kPlain, [&](X64Context& c, uint64_t) { u.raise(c, place(f, 1), c.r[RSP] + 0x20, info); });
        top = u.add(kPlain, [&](X64Context& c, uint64_t) { u.call(c, place(top, 1), f); }, {3});
        info = u.thrown(0, 0, {{".H", kSimple, 0, 4}});
        const uint32_t caught = u.block([&](X64Context& c, uint64_t) { u.go_on(c, place(top, 3)); });
        u.cxx(f, {{-1, bad}}, {}, {{place(f, 1), 0}});
        u.cxx(top, {{-1}, {-1}}, {{0, 0, 1, {{0, 0, 0, caught, place(top, 3)}}}}, {{place(top, 1), 0}});
        CHECK(has(u.run_out(top), "int: it left a destructor"));

        // The function that catches was generated without places to go on: that is said, with its name.
        u.of(f).data.clear();
        u.of(f).flags = 0;
        u.of(top).resume.clear();
        x64::set_fatal_handler(&stopped);
        g_fatal.clear();
        try { u.run(top); } catch (const Stopped&) {}
        x64::set_fatal_handler(nullptr);
        CHECK(has(g_fatal, "resume_points") && has(g_fatal, "title.exe+"));
    }
}

// ---------------------------------------------------------------------------------------------------- __try
// f: __try { g } __except (filter) {}      g: __try { raise } __finally {}
TEST_CASE(structured) {
    enum class Case { Taken, GoesOn, Refused, Cxx, InFinally, InFilter };
    for (const Case which : {Case::Taken, Case::GoesOn, Case::Refused, Case::Cxx, Case::InFinally, Case::InFilter}) {
        Title t;
        uint32_t f = 0, g = 0, filter = 0, last = 0, info = 0, asked = 0;
        const uint32_t code = which == Case::Cxx ? 0xE06D7363 : 0xC000008E;
        g = t.add(kPlain, [&](X64Context& c, uint64_t) {
            const X64Context before = c;
            if (which == Case::Cxx) t.raise(c, place(g, 1), c.r[RSP] + 0x20, info);
            else t.raise_code(c, place(g, 1), code, 0, {7, 8});
            CHECK(std::memcmp(&before, &c, sizeof c) == 0);     // RaiseException returned, and nothing changed
            say("went on");
        });
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) {
            const uint64_t frame = c.r[RSP];
            c.r[RBX] = 3;
            if (at == kStart) t.call(c, place(f, 1), g);
            else { say("except"); CHECK_EQ(c.r[RAX], which == Case::InFinally || which == Case::InFilter ? 0xC0000005 : code); }
            CHECK_EQ(c.r[RSP], frame);
            say("after");
        }, {4, 5});
        filter = t.add(kPlain, [&](X64Context& c, uint64_t) {
            const uint64_t record = word_at(c.r[RCX]), context = word_at(c.r[RCX] + 8);
            const uint32_t given = x64_load_plain<uint32_t>(record);
            say(given == 0xC0000005 ? "filter2" : "filter");
            if (given == 0xC000008E) CHECK(x64_load_plain<uint32_t>(record + 24) == 2 && word_at(record + 32) == 7 && word_at(record + 40) == 8);
            if (given != 0xC0000005) CHECK(word_at(record + 16) == image() + place(g, 1) && word_at(context + 0xF8) == image() + place(g, 1));
            if (++asked == 1 && which == Case::InFilter) t.raise_code(c, place(filter, 1), 0xC0000005);
            c.r[RAX] = which == Case::GoesOn ? 0xFFFFFFFF : which == Case::Refused ? 0 : 1;
        });
        last = t.add(kPlain, [&](X64Context& c, uint64_t) {
            CHECK_EQ(c.r[RCX], 1);
            say("finally");
            if (which == Case::InFinally) t.raise_code(c, place(last, 1), 0xC0000005);
        });
        info = t.thrown(0, 0, {{".H", kSimple, 0, 4}});
        t.handler(g, {1, place(g, 0), place(g, 2), last, 0});
        t.handler(f, {2, place(f, 0), place(f, 2), filter, place(f, 4), place(f, 0), place(f, 3), 1, place(f, 5)});         // the outer one takes everything
        t.run(f);
        CHECK_TEXT(said(), which == Case::GoesOn ? "filter went on after"
                                 : which == Case::InFinally ? "filter finally filter2 except after"
                                 : which == Case::InFilter ? "filter filter2 finally except after" : "filter finally except after");
        CHECK_EQ(asked, which == Case::InFinally || which == Case::InFilter ? 2 : 1);
    }
}
TEST_CASE(structured_and_cxx) {                                 // catch (...) takes it, unless the function was compiled for C++ exceptions only
    for (const int version : {3, 4}) for (const bool only_cxx : {false, true}) {
        Title t(version);
        uint32_t f = 0, g = 0;
        g = t.add(kPlain, [&](X64Context& c, uint64_t) { t.raise_code(c, place(g, 1), 0xC0000094, 1); });
        f = t.add(kPlain, [&](X64Context& c, uint64_t at) { if (at == kStart) t.call(c, place(f, 1), g); say("after"); }, {3});
        const uint32_t caught = t.block([&](X64Context& c, uint64_t) { say("caught"); t.go_on(c, place(f, 3)); });
        t.cxx(g, {{-1, t.says("~g0")}}, {}, {{place(g, 1), 0}}, only_cxx ? 1 : 0);
        t.cxx(f, {{-1}, {-1}}, {{0, 0, 1, {{0, 0, 0, caught, place(f, 3)}}}}, {{place(f, 1), 0}}, only_cxx ? 1 : 0);
        if (only_cxx) CHECK(has(t.run_out(f), ": nobody catches it")); else t.run(f);
        CHECK_TEXT(said(), only_cxx ? "" : "~g0 caught after");
    }
}

// ---------------------------------------------------------------------------------------------------- the unwinder alone
TEST_CASE(epilogues) {
    Title t;
    const uint32_t f = t.add({{Step::Push, RBX}, {Step::Push, RDI}, {Step::Allocate, 0, 0x20}}, {});
    t.handler(f, {0});
    t.start();
    const uint8_t code[] = {0x48, 0x83, 0xC4, 0x20, 0x5F, 0x5B, 0xC3};                             // add rsp, 32; pop rdi; pop rbx; ret
    std::memcpy(g_image + f + kSlot - sizeof code, code, sizeof code);
    const uint32_t end = f + kSlot;
    // Version 2 says where it is: 3 bytes at the end, without the add.
    const uint8_t version2[] = {2 | 3 << 3, 12, 4, 0, 3, 6 | 1 << 4, 12, 2 | 3 << 4, 8, 0 | 7 << 4, 4, 0 | 3 << 4, 0x00, 0x50, 0, 0};
    const uint32_t listed = t.put(version2, sizeof version2);
    const uint64_t stack[] = {0, 0, 0, 0, 0x71, 0x31, 0xAAAA, 0xBBBB};
    const uint64_t bottom = reinterpret_cast<uint64_t>(stack);
    struct { uint32_t at; uint64_t rsp, rdi, rbx; bool asked; } const cases[] = {
        {f + 0x60, 0, 0, 0, true},
        {end - 7, 0, 0, 0, false}, {end - 3, 32, 0, 0, false}, {end - 2, 40, 0x71, 0, false}, {end - 1, 48, 0x71, 0x31, false},
        {f, 48, 0x71, 0x31, false}, {f + 8, 32, 0, 0, false},   // at the start, and before the allocation
    };
    for (const bool second : {false, true}) for (const auto& k : cases) {
        const msvc::Span span = msvc::image_at(image());
        msvc::RuntimeFunction entry;
        CHECK(msvc::entry_at(span, k.at, entry) && entry.begin == f && msvc::start_of(span, entry) == f);
        if (second) entry.unwind = listed;
        msvc::Registers r;
        r.r[RSP] = bottom + k.rsp; r.r[RDI] = k.rdi; r.r[RBX] = k.rbx;
        r.pc = image() + k.at;
        msvc::Function out;
        CHECK(msvc::virtual_unwind(span, entry, r, out));
        CHECK(r.r[RSP] == bottom + 56 && r.r[RDI] == 0x71 && r.r[RBX] == 0x31 && r.pc == 0xAAAA);
        CHECK_EQ(out.takes, k.asked || (second && k.at == end - 7));                               // for version 2 the add is not in the epilogue
    }
    msvc::RuntimeFunction none;
    CHECK(!msvc::entry_at(msvc::image_at(image()), end, none));
}

#if defined(_WIN32) && defined(_M_X64)
// Every call in some of the system's own libraries: unwinds from its return address over a stack of random numbers, as RtlVirtualUnwind does.
TEST_CASE(as_windows) {
    std::vector<uint64_t> stack(1 << 20);
    uint64_t random = 88172645463325252ull;
    const auto next = [&] { random ^= random << 13; random ^= random >> 7; random ^= random << 17; return random; };
    for (uint64_t& w : stack) w = next();
    const uint64_t bottom = (reinterpret_cast<uint64_t>(stack.data()) + 15) & ~uint64_t(15);
    size_t same = 0, different = 0, asked = 0, unknown = 0;
    for (const wchar_t* name : {L"ntdll.dll", L"kernelbase.dll", L"ucrtbase.dll", L"combase.dll"}) {
        const HMODULE module = LoadLibraryW(name);
        if (!module) continue;
        const uint64_t base = reinterpret_cast<uint64_t>(module);
        const auto* header = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const msvc::Span span = {base, header->OptionalHeader.SizeOfImage};
        const IMAGE_DATA_DIRECTORY& table = header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        const auto* entries = reinterpret_cast<const msvc::RuntimeFunction*>(base + table.VirtualAddress);
        for (uint32_t i = 0; i < table.Size / 12; i += 3) for (uint32_t at = entries[i].begin + 5; at < entries[i].end; ++at) {
            if (*reinterpret_cast<const uint8_t*>(base + at - 5) != 0xE8) continue;
            const uint64_t target = at + uint64_t(int64_t(msvc::load<int32_t>(base + at - 4)));
            msvc::RuntimeFunction callee, entry;
            if (!span.has(target) || !msvc::entry_at(span, target, callee) || callee.begin != target || !msvc::entry_at(span, at, entry)) continue;
            CONTEXT context{};
            context.ContextFlags = CONTEXT_FULL;
            msvc::Registers r;
            for (int k = 0; k < 16; ++k) {
                (&context.Rax)[k] = r.r[k] = bottom + 16 * (4096 + next() % 200000);
                context.FltSave.XmmRegisters[k].Low = r.x[k][0] = next();
                r.x[k][1] = next();
                context.FltSave.XmmRegisters[k].High = LONGLONG(r.x[k][1]);
            }
            context.Rip = r.pc = base + at;
            msvc::Function out;
            if (!msvc::virtual_unwind(span, entry, r, out)) { ++unknown; continue; }               // version 3, in the newest Windows
            DWORD64 found = 0, establisher = 0;
            void* data = nullptr;
            const bool cleaning = i & 1;
            const DWORD kind = cleaning ? UNW_FLAG_UHANDLER : UNW_FLAG_EHANDLER;
            PRUNTIME_FUNCTION theirs = RtlLookupFunctionEntry(base + at, &found, nullptr);
            const auto handler = reinterpret_cast<uint64_t>(RtlVirtualUnwind(kind, base, base + at, theirs, &context, &data, &establisher, nullptr));
            bool equal = context.Rip == r.pc && handler == ((cleaning ? out.cleans : out.takes) ? base + out.handler : 0);
            if (handler) equal = equal && establisher == out.establisher && reinterpret_cast<uint64_t>(data) == base + out.data;
            for (int k = 0; k < 16; ++k) {
                const M128A& x = context.FltSave.XmmRegisters[k];
                equal = equal && (&context.Rax)[k] == r.r[k] && x.Low == r.x[k][0] && uint64_t(x.High) == r.x[k][1];
            }
            asked += handler != 0;
            if (equal) ++same;
            else if (++different <= 5) std::printf("  different: %ls+%x in the function at %x\n", name, at, entry.begin);
        }
    }
    std::printf("  Compared with RtlVirtualUnwind: %zu return addresses, %zu with a handler; %zu more have unwind data of a later version\n", same, asked,
                unknown);
    CHECK_EQ(different, 0);
    CHECK(same > 10000 && asked > 1000 && unknown < same / 20);
}
#endif

TEST_CASE(names) {
    const std::pair<const char*, const char*> cases[] = {
        {".H", "int"}, {".PEAD", "char *"}, {".PEBD", "const char *"}, {".?AVProblem@@", "Problem"},
        {".?AUlength_error@std@@", "std::length_error"}, {".PEAVBase@title@@", "title::Base *"},
        {".PE$AAVException@Platform@@", "Platform::Exception ^"}, {".?AW4Colour@@", "Colour"}, {".PEAPEAX", "void * *"}, {"._N", "bool"}, {"._J", "__int64"},
        {".?AV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@", "std::basic_string<char, std::char_traits<char>, std::allocator<char>>"},
        {".?AV?$Fixed@H$07$0?0$0BA@@title@@", "title::Fixed<int, 8, -1, 16>"}, {".?AVHidden@?A0x1f2e3d4c@@", "(anonymous)::Hidden"},
        {".P6AXHPEBD@Z", "void (*)(int, const char *)"},
        {".P6AHXZ", "int (*)(void)"}, {".?AV?$Pair@PEBDPEBD@@", "Pair<const char *, const char *>"}, {".?AV?$Pair@PEBD0@@", "Pair<const char *, const char *>"},
        {".?AVLocal@?1??main@@YAHXZ@", ".?AVLocal@?1??main@@YAHXZ@"}, {".?AV", ".?AV"}, {"", ""}, {"nothing", "nothing"},
    };
    for (const auto& [decorated, readable] : cases) CHECK_TEXT(msvc::readable_type(decorated), readable);
}

TEST_MAIN_BEGIN
    RUN(order);
    RUN(registers);
    RUN(matching);
    RUN(objects);
    RUN(out_of_a_catch_block);
    RUN(inside_a_catch_block);
    RUN(across_the_host);
    RUN(pieces);
    RUN(uncaught);
    RUN(structured);
    RUN(structured_and_cxx);
    RUN(epilogues);
#if defined(_WIN32) && defined(_M_X64)
    RUN(as_windows);
#endif
    RUN(names);
TEST_MAIN_END
