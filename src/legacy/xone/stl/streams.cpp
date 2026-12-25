// std::ios_base, basic_ios, basic_istream, basic_ostream and basic_iostream, for char and wchar_t.
//
// basic_ios is a virtual base: a stream starts with a pointer to a table that says how far its basic_ios is, because in the program's classes (a stringstream)
// it is somewhere else. Constructors take one argument more, whether they construct that base; destructors take the address where the base would be if the object
// were just theirs, and never destroy it. Before basic_ios there is an int (vtordisp): how much farther it is than in a complete object of the class running.
#include "stl/stl.hpp"

#include <iterator>
#include <mutex>

namespace nue::legacy::xone::stl {
namespace {
// ---- std::iostream_category(), for ios_base::failure
struct String { union { char small[16]; char* large; }; uint64_t size, capacity; };
struct Condition { int32_t value, unused; const void* category; };
void* remove_category(void* category, uint32_t) { return category; }
const char* category_name(void*) { return "iostream"; }
String* category_message(void*, String* out, int32_t code) {
    const char* text = code == 1 ? "iostream stream error" : "unknown error";
    const size_t n = std::strlen(text);
    *out = {};
    out->size = n; out->capacity = 15;
    if (n > 15) { out->capacity = 31; out->large = static_cast<char*>(crt::allocate(32)); }
    std::memcpy(n > 15 ? out->large : out->small, text, n + 1);
    return out;
}
Condition* category_condition(void* category, Condition* out, int32_t code) { *out = {code, 0, category}; return out; }
bool same_condition(void* category, int32_t code, const Condition* with) { return with->category == category && with->value == code; }
bool same_code(void* category, const Condition* with, int32_t code) { return with->category == category && with->value == code; }
const void* stream_category() {
    static const uint64_t* category = cxx::functions(cxx::locator({{".?AV_Iostream_error_category@std@@", 0}, {".?AV_Generic_error_category@std@@", 0}, {".?AVerror_category@std@@", 0}}),
        {host<&remove_category>("std::error_category::~error_category"), host<&category_name>("std::error_category::name"), host<&category_message>("std::error_category::message"),
         host<&category_condition>("std::error_category::default_error_condition"), host<&same_condition>("std::error_category::equivalent"), host<&same_code>("std::error_category::equivalent")});
    return &category;
}

// ---- where each class has its basic_ios
enum Kind : unsigned { kInput, kOutput, kBoth };
constexpr int32_t kBases[3][2] = {{0, 0x18}, {0, 0x10}, {0, 0x20}};
constexpr int32_t kOutputInBoth[2] = {0, 0x10};
struct Input : Stream { int64_t count; };                        // basic_istream: what gcount says
struct Both : Input { Stream output; };
static_assert(sizeof(Input) == 0x10 && sizeof(Both) == 0x18);

void nothing(void*) {}
#define NOTHING host<&nothing>("basic_ios::_Add_vtordisp")
template <class C> const char* class_name(const char* narrow, const char* wide) { return sizeof(C) == 1 ? narrow : wide; }
#define NAMED(name) class_name<C>(".?AV?$" name "@DU?$char_traits@D@std@@@std@@", ".?AV?$" name "@_WU?$char_traits@_W@std@@@std@@")

void destroy_base(X64Context& c, Base* b);
Base* remove_base(X64Context& c, Base* b, uint32_t flags) { destroy_base(c, b); if (flags & 1) crt::release(b); return b; }
constexpr cxx::BaseAt kIosBase{".?AVios_base@std@@", 0}, kIosStorage{".?AV?$_Iosb@H@std@@", 0};
const uint64_t* base_table() { static const uint64_t* t = cxx::functions(cxx::locator({kIosBase, kIosStorage}), {host<&remove_base>("std::ios_base::~ios_base")}); return t; }
template <class C> const uint64_t* ios_table() { static const uint64_t* t = cxx::functions(cxx::locator({{NAMED("basic_ios"), 0}, kIosBase, kIosStorage}), {host<&remove_base>("basic_ios::~basic_ios"), NOTHING, NOTHING}); return t; }

// The virtual destructor of a complete stream: `at` is its basic_ios.
template <class C, Kind K> void destroy_stream(X64Context& c, uint8_t* at);
template <class C, Kind K> Stream* remove_stream(X64Context& c, uint8_t* at, uint32_t flags) {
    int32_t farther;
    std::memcpy(&farther, at - 4, 4);
    at -= farther;
    auto* s = reinterpret_cast<Stream*>(at - kBases[K][1]);
    Base* b = base_of(s);
    destroy_stream<C, K>(c, at);
    destroy_base(c, b);
    if (flags & 1) crt::release(s);
    return s;
}
template <class C, Kind K> const uint64_t* stream_table() {
    static const uint64_t* t = cxx::functions(cxx::locator({{K == kInput ? NAMED("basic_istream") : K == kOutput ? NAMED("basic_ostream") : NAMED("basic_iostream"), 0}, {NAMED("basic_ios"), kBases[K][1]}, {".?AVios_base@std@@", kBases[K][1]}}, uint32_t(kBases[K][1])),
        {host<&remove_stream<C, K>>("std::basic stream destructor"), NOTHING, NOTHING});
    return t;
}
template <class C, Kind K> void become(Stream* s) {              // the object is one of this class from now on
    Base* b = base_of(s);
    b->vtable = stream_table<C, K>();
    const int32_t farther = s->bases[1] - kBases[K][1];
    std::memcpy(reinterpret_cast<uint8_t*>(b) - 4, &farther, 4);
}

// ---- ios_base
std::mutex g_standard_lock;
struct { Base* stream; int32_t open; } g_standard[8];            // streams said to be standard: destroyed when nobody has them any more
void initialize(Base* b) {
    b->standard = 0; b->state = 0; b->exceptions = 0; b->flags = kSkipSpaces | kDecimal; b->precision = 6; b->width = 0; b->slots = nullptr; b->callbacks = nullptr;
    b->locale = static_cast<Locale*>(crt::allocate(16));
    b->locale->pointer = global_locale();
    hold(b->locale->pointer);
}
void destroy_base(X64Context& c, Base* b) {
    b->vtable = base_table();
    if (b->standard) { std::lock_guard lock(g_standard_lock); auto& s = g_standard[b->standard & 7]; if (--s.open > 0) return; s.stream = nullptr; }
    for (Callback* f = b->callbacks; f; f = f->next) call_guest<void>(c, f->function, 0, b, f->index);          // erase_event
    for (Slot* s = std::exchange(b->slots, nullptr); s;) { Slot* after = s->next; crt::release(s); s = after; }
    for (Callback* f = std::exchange(b->callbacks, nullptr); f;) { Callback* after = f->next; crt::release(f); f = after; }
    if (Locale* l = std::exchange(b->locale, nullptr)) { drop(c, l->pointer); crt::release(l); }
}
void add_standard(Base* b) {
    std::lock_guard lock(g_standard_lock);
    uint64_t i = 1;
    while (i < 7 && g_standard[i].stream && g_standard[i].stream != b) ++i;
    b->standard = i;
    g_standard[i].stream = b;
    ++g_standard[i].open;
}
int32_t flags(const Base* b) { return b->flags; }
int64_t width(const Base* b) { return b->width; }
int64_t set_width(Base* b, int64_t n) { return std::exchange(b->width, n); }
Locale* locale_of(const Base* b, Locale* out) { hold(b->locale->pointer); out->pointer = b->locale->pointer; return out; }

// ---- basic_ios
template <class C> Ios<C>* construct_ios(Ios<C>* s) { s->vtable = ios_table<C>(); return s; }
template <class C> void initialize_ios(X64Context& c, Ios<C>* s, Buffer<C>* b, bool standard) {
    initialize(s);
    s->buffer = b; s->tie = nullptr; s->fill = C(' ');
    if (!b) set_state(c, s, kBad);
    if (standard) add_standard(s);
}
template <class C> Buffer<C>* buffer_of(const Ios<C>* s) { return s->buffer; }
template <class C> C widen(const Ios<C>*, char ch) { return C(uint8_t(ch)); }

// ---- the streams
template <class C, Kind K> void construct_virtual(Stream* s) {
    s->bases = kBases[K];
    if constexpr (K == kBoth) static_cast<Both*>(s)->output.bases = kOutputInBoth;
    construct_ios(ios_of<C>(s));
}
template <class C> Stream* construct_input(X64Context& c, Input* s, Buffer<C>* b, bool standard, int32_t whole) {
    if (whole) construct_virtual<C, kInput>(s);
    become<C, kInput>(s);
    s->count = 0;
    initialize_ios(c, ios_of<C>(s), b, standard);
    return s;
}
template <class C> Stream* construct_output_as(X64Context& c, Stream* s, Buffer<C>* b, bool standard, int32_t whole) {
    if (whole) construct_virtual<C, kOutput>(s);
    become<C, kOutput>(s);
    initialize_ios(c, ios_of<C>(s), b, standard);
    return s;
}
template <class C> Stream* construct_both(X64Context& c, Both* s, Buffer<C>* b, int32_t whole) {
    if (whole) construct_virtual<C, kBoth>(s);
    construct_input<C>(c, s, b, false, 0);
    become<C, kOutput>(&s->output);
    become<C, kBoth>(s);
    return s;
}
template <class C, Kind K> void destroy_stream(X64Context& c, uint8_t* at) {
    auto* s = reinterpret_cast<Stream*>(at - kBases[K][1]);
    become<C, K>(s);
    if constexpr (K == kBoth) { become<C, kOutput>(&static_cast<Both*>(s)->output); become<C, kInput>(s); }
    (void)c;
}
template <class C> void set_state_of(X64Context& c, Ios<C>* s, int32_t state, bool again) { set_state(c, s, state, again); }
template <class C> void clear_of(X64Context& c, Ios<C>* s, int32_t state, bool again) { clear(c, s, state, again); }

#define OF_D "@DU?$char_traits@D@std@@@std@@"
#define OF_W "@_WU?$char_traits@_W@std@@@std@@"
#define BUFFER_D "PEAV?$basic_streambuf@DU?$char_traits@D@std@@@1@"
#define BUFFER_W "PEAV?$basic_streambuf@_WU?$char_traits@_W@std@@@1@"
using D = char; using W = char16_t;
const Export kExports[] = {
    NUE_STL_DATA("??_7ios_base@std@@6B@", base_table()), NUE_STL_DATA("??_7?$basic_ios" OF_D "6B@", ios_table<D>()), NUE_STL_DATA("??_7?$basic_ios" OF_W "6B@", ios_table<W>()),
    NUE_STL_DATA("??_7?$basic_ostream" OF_D "6B@", (stream_table<D, kOutput>())), NUE_STL("?_Ios_base_dtor@ios_base@std@@CAXPEAV12@@Z", destroy_base), NUE_STL("?flags@ios_base@std@@QEBAHXZ", flags),
    NUE_STL("?width@ios_base@std@@QEBA_JXZ", width), NUE_STL("?width@ios_base@std@@QEAA_J_J@Z", set_width), NUE_STL("?getloc@ios_base@std@@QEBA?AVlocale@2@XZ", locale_of),
    NUE_STL("??0?$basic_ios" OF_D "IEAA@XZ", construct_ios<D>), NUE_STL("??0?$basic_ios" OF_W "IEAA@XZ", construct_ios<W>), NUE_STL("??1?$basic_ios" OF_D "UEAA@XZ", destroy_base), NUE_STL("??1?$basic_ios" OF_W "UEAA@XZ", destroy_base),
    NUE_STL("?clear@?$basic_ios" OF_D "QEAAXH_N@Z", clear_of<D>), NUE_STL("?setstate@?$basic_ios" OF_D "QEAAXH_N@Z", set_state_of<D>), NUE_STL("?setstate@?$basic_ios" OF_W "QEAAXH_N@Z", set_state_of<W>),
    NUE_STL("?rdbuf@?$basic_ios" OF_W "QEBAPEAV?$basic_streambuf@_WU?$char_traits@_W@std@@@2@XZ", buffer_of<W>), NUE_STL("?widen@?$basic_ios" OF_W "QEBA_WD@Z", widen<W>),
    NUE_STL("??0?$basic_istream" OF_D "QEAA@" BUFFER_D "_N@Z", construct_input<D>), NUE_STL("??0?$basic_istream" OF_W "QEAA@" BUFFER_W "_N@Z", construct_input<W>),
    NUE_STL("??0?$basic_ostream" OF_D "QEAA@" BUFFER_D "_N@Z", construct_output_as<D>), NUE_STL("??0?$basic_ostream" OF_W "QEAA@" BUFFER_W "_N@Z", construct_output_as<W>),
    NUE_STL("??0?$basic_iostream" OF_D "QEAA@" BUFFER_D "@Z", construct_both<D>), NUE_STL("??0?$basic_iostream" OF_W "QEAA@" BUFFER_W "@Z", construct_both<W>),
    NUE_STL("??1?$basic_istream" OF_D "UEAA@XZ", (destroy_stream<D, kInput>)), NUE_STL("??1?$basic_istream" OF_W "UEAA@XZ", (destroy_stream<W, kInput>)), NUE_STL("??1?$basic_ostream" OF_D "UEAA@XZ", (destroy_stream<D, kOutput>)),
    NUE_STL("??1?$basic_ostream" OF_W "UEAA@XZ", (destroy_stream<W, kOutput>)), NUE_STL("??1?$basic_iostream" OF_D "UEAA@XZ", (destroy_stream<D, kBoth>)), NUE_STL("??1?$basic_iostream" OF_W "UEAA@XZ", (destroy_stream<W, kBoth>)),
    NUE_STL("?_Add_vtordisp1@?$basic_ios" OF_D "UEAAXXZ", nothing), NUE_STL("?_Add_vtordisp1@?$basic_ios" OF_W "UEAAXXZ", nothing), NUE_STL("?_Add_vtordisp2@?$basic_ios" OF_D "UEAAXXZ", nothing), NUE_STL("?_Add_vtordisp2@?$basic_ios" OF_W "UEAAXXZ", nothing),
    NUE_STL("?_Add_vtordisp1@?$basic_istream" OF_D "UEAAXXZ", nothing), NUE_STL("?_Add_vtordisp1@?$basic_istream" OF_W "UEAAXXZ", nothing), NUE_STL("?_Add_vtordisp2@?$basic_ostream" OF_D "UEAAXXZ", nothing), NUE_STL("?_Add_vtordisp2@?$basic_ostream" OF_W "UEAAXXZ", nothing),
    NUE_STL("?_Ipfx@?$basic_istream" OF_D "QEAA_N_N@Z", begin_input<D>), NUE_STL("?_Ipfx@?$basic_istream" OF_W "QEAA_N_N@Z", begin_input<W>), NUE_STL("?_Osfx@?$basic_ostream" OF_D "QEAAXXZ", end_output<D>), NUE_STL("?_Osfx@?$basic_ostream" OF_W "QEAAXXZ", end_output<W>),
    NUE_STL("?flush@?$basic_ostream" OF_D "QEAAAEAV12@XZ", flush<D>), NUE_STL("?flush@?$basic_ostream" OF_W "QEAAAEAV12@XZ", flush<W>),
};
}  // namespace

template <class C> void clear(X64Context& c, Ios<C>* s, int32_t state, bool again) {
    s->state = (s->buffer ? state : state | kBad) & kStates;
    const int32_t wanted = s->state & s->exceptions;
    if (!wanted) return;
    if (again) cxx::raise(c, nullptr, nullptr);                  // throw;
    cxx::raise_failure(c, wanted & kBad ? "ios_base::badbit set" : wanted & kFail ? "ios_base::failbit set" : "ios_base::eofbit set", {1, 0, stream_category()});
}
template <class C> bool synchronise(X64Context& c, Ios<C>* i) { return call_method<int32_t>(c, i->buffer, kSync) != -1; }
template <class C> Stream* flush(X64Context& c, Stream* s) { return insert<C>(c, s, [&](Ios<C>* i) { return synchronise(c, i); }); }
template <class C> bool begin_input(X64Context& c, Stream* s, bool keep_spaces) {
    Ios<C>* i = ios_of<C>(s);
    if (!i->state) {
        if (i->tie) flush<C>(c, static_cast<Stream*>(i->tie));
        if (!keep_spaces && (i->flags & kSkipSpaces))
            for (auto ch = peek(c, i->buffer);; ch = next(c, i->buffer)) {
                if (ch == Traits<C>::kEnd) { set_state(c, i, kEof); break; }
                if (!(character_table()[uint32_t(ch) < 256 ? ch : 0] & 8)) break;
            }
        if (!i->state) return true;
    }
    set_state(c, i, kFail);
    return false;
}
template <class C> void end_output(X64Context& c, Stream* s) {
    Ios<C>* i = ios_of<C>(s);
    if ((i->flags & kUnitBuffer) && !i->state && !synchronise(c, i)) set_state(c, i, kBad);
}
template <class C> void construct_output(Stream* s, Buffer<C>* b) {
    construct_virtual<C, kOutput>(s);
    become<C, kOutput>(s);
    Ios<C>* i = ios_of<C>(s);
    initialize(i);
    i->buffer = b; i->tie = nullptr; i->fill = C(' ');
}
#define INSTANCES(C) \
    template void clear<C>(X64Context&, Ios<C>*, int32_t, bool); template Stream* flush<C>(X64Context&, Stream*); template bool begin_input<C>(X64Context&, Stream*, bool); template void end_output<C>(X64Context&, Stream*); \
    template void construct_output<C>(Stream*, Buffer<C>*);
INSTANCES(char) INSTANCES(char16_t)
void add_streams() { add_library(kLibrary, kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::stl
