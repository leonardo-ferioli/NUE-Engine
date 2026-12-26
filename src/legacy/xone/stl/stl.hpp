// msvcp110: the C++ library of a title built with Visual C++ 2012. Most of that library is templates, which are in the program already; what the program asks
// for is their common part, and the program's own classes derive from it and read its members. The layouts come from the program's side of that contract, and
// tests/legacy/xone/test_msvcp_windows.cpp compares layouts and results with the library that comes with Windows programs; no code of Microsoft's is used.
// One file per part, each with its table of exports. The only locale is "C".
#pragma once
#include "crt/crt.hpp"
#include "cxx/std_exceptions.hpp"
#include "nue_legacy/xone/com.hpp"

#include <string>

namespace nue::legacy::xone::stl {
inline constexpr const char* kLibrary = "msvcp110.dll";
void add_small(); void add_containers(); void add_queue(); void add_locale(); void add_buffers(); void add_streams(); void add_numbers(); void add_console();
void add_exports();

// ---- locale
struct Facet { const uint64_t* vtable; std::atomic<uint32_t> references; uint32_t unused; };
struct Text { char* pointer; char none; };                      // _Yarn<char>: a text that is copied
struct Implementation : Facet {                                 // locale::_Locimp
    Facet** facets; uint64_t count;
    int32_t categories; bool transparent;
    Text name;
};
static_assert(sizeof(Implementation) == 0x38);
struct Locale { Implementation* pointer; };
void set_text(Text& t, const char* text);
Implementation* global_locale();                                // without one more reference
void hold(Implementation* l);
void drop(X64Context& c, Implementation* l);
struct Classification { uint32_t page; const int16_t* table; int32_t owned; char16_t* locale; };         // _Ctypevec: _UPPER 1, _LOWER 2, _DIGIT 4, _SPACE 8, _PUNCT 16, _CONTROL 32, _BLANK 64, _HEX 128, letter 256
const int16_t* character_table();

// ---- streams
template <class C> struct Traits;
template <> struct Traits<char> { using Int = int32_t; static constexpr Int kEnd = -1; static Int from(char ch) { return Int(uint8_t(ch)); } };
template <> struct Traits<char16_t> { using Int = uint16_t; static constexpr Int kEnd = 0xFFFF; static Int from(char16_t ch) { return ch; } };

template <class C> struct Buffer {                              // basic_streambuf: the pointers to pointers may lead to a derived class' own
    const uint64_t* vtable;
    C *get_first, *put_first, **first_get, **first_put, *get_next, *put_next, **next_get, **next_put;
    int32_t get_count, put_count, *count_get, *count_put;
    Locale* locale;
    int64_t available() const { return *next_get ? *count_get : 0; }
    int64_t room() const { return *next_put ? *count_put : 0; }
    C* take() { --*count_get; return (*next_get)++; }
    C* give() { --*count_put; return (*next_put)++; }
};
static_assert(sizeof(Buffer<char>) == 0x68 && offsetof(Buffer<char>, locale) == 0x60);
enum BufferSlot : unsigned { kDelete, kLock, kUnlock, kOverflow, kPutBack, kShowMany, kUnderflow, kUflow, kGetMany, kPutMany, kSeekOffset, kSeekPosition, kSetBuffer, kSync, kImbue };
template <class C> typename Traits<C>::Int peek(X64Context& c, Buffer<C>* b);        // sgetc
template <class C> typename Traits<C>::Int bump(X64Context& c, Buffer<C>* b);        // sbumpc
template <class C> typename Traits<C>::Int next(X64Context& c, Buffer<C>* b);        // snextc
template <class C> typename Traits<C>::Int put(X64Context& c, Buffer<C>* b, C ch);   // sputc
template <class C> void construct_buffer(Buffer<C>* b);
template <class C> void destroy_buffer(X64Context& c, Buffer<C>* b);
template <class C> const uint64_t* buffer_functions();

enum State : int32_t { kEof = 1, kFail = 2, kBad = 4, kStates = 0x17 };
enum Flags : int32_t {
    kSkipSpaces = 1, kUnitBuffer = 2, kUpper = 4, kShowBase = 8, kShowPoint = 0x10, kShowPlus = 0x20, kLeft = 0x40, kRight = 0x80, kInternal = 0x100, kDecimal = 0x200, kOctal = 0x400, kHexadecimal = 0x800, kScientific = 0x1000,
    kFixed = 0x2000, kAlpha = 0x4000
};
struct Slot { Slot* next; int32_t index; int32_t integer; void* pointer; };          // what iword and pword keep
struct Callback { Callback* next; int32_t index; uint64_t function; };
struct Base {                                                   // ios_base
    const uint64_t* vtable;
    uint64_t standard;                                          // which of cin, cout... it is; those are not destroyed
    int32_t state, exceptions, flags;
    int64_t precision, width;
    Slot* slots; Callback* callbacks;
    Locale* locale;
};
template <class C> struct Ios : Base { Buffer<C>* buffer; void* tie; C fill; };      // basic_ios; tie: a basic_ostream
static_assert(sizeof(Base) == 0x48);
static_assert(sizeof(Ios<char>) == 0x60);
struct Stream { const int32_t* bases; };                        // basic_istream, basic_ostream: where basic_ios is, from here
inline Base* base_of(Stream* s) { return reinterpret_cast<Base*>(reinterpret_cast<uint8_t*>(s) + s->bases[1]); }
template <class C> Ios<C>* ios_of(Stream* s) { return static_cast<Ios<C>*>(base_of(s)); }
template <class C> void clear(X64Context& c, Ios<C>* s, int32_t state, bool again = false);
template <class C> void set_state(X64Context& c, Ios<C>* s, int32_t state, bool again = false) { if (state) clear(c, s, s->state | state, again); }
template <class C> Stream* flush(X64Context& c, Stream* s);
template <class C> bool begin_input(X64Context& c, Stream* s, bool keep_spaces);     // _Ipfx
template <class C> void end_output(X64Context& c, Stream* s);                        // _Osfx
template <class C> void construct_output(Stream* s, Buffer<C>* b);                   // a complete basic_ostream: 0x70 bytes

// _Lock and _Unlock of the stream's buffer, around every operation.
template <class C> struct Locked {
    X64Context& c; Buffer<C>* b;
    Locked(X64Context& context, Stream* s) : c(context), b(ios_of<C>(s)->buffer) { if (b) call_method<void>(c, b, kLock); }
    ~Locked() noexcept(false) { if (b) call_method<void>(c, b, kUnlock); }
};

// basic_ostream::sentry and what every inserter does around its work: `write` says whether the characters went out.
template <class C, class F> Stream* insert(X64Context& c, Stream* s, F&& write) {
    Locked<C> locked(c, s);
    Ios<C>* i = ios_of<C>(s);
    if (!i->state && i->tie) flush<C>(c, static_cast<Stream*>(i->tie));
    int32_t state = 0;
    if (!i->state && !write(i)) state = kBad;
    set_state(c, i, state);
    end_output<C>(c, s);
    return s;
}
}  // namespace nue::legacy::xone::stl
#define NUE_STL(exported, function) NUE_XONE_EXPORT_AS("msvcp110.dll", exported, function, Done, "")
#define NUE_STL_AS(exported, function, status, note) NUE_XONE_EXPORT_AS("msvcp110.dll", exported, function, status, note)
#define NUE_STL_DATA(exported, expression) ::nue::legacy::xone::Export { exported, 0, [] { return reinterpret_cast<uint64_t>(expression); }, ::nue::legacy::xone::Status::Done, "" }
