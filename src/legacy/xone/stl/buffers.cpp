// std::basic_streambuf, for char and wchar_t: the base class of the program's string and memory buffers.
#include "stl/stl.hpp"

#include <algorithm>
#include <iterator>
#include <limits>

namespace nue::legacy::xone::stl {
template <class C> typename Traits<C>::Int peek(X64Context& c, Buffer<C>* b) { return b->available() > 0 ? Traits<C>::from(**b->next_get) : call_method<typename Traits<C>::Int>(c, b, kUnderflow); }
template <class C> typename Traits<C>::Int bump(X64Context& c, Buffer<C>* b) { return b->available() > 0 ? Traits<C>::from(*b->take()) : call_method<typename Traits<C>::Int>(c, b, kUflow); }
template <class C> typename Traits<C>::Int next(X64Context& c, Buffer<C>* b) {
    if (b->available() > 1) { b->take(); return Traits<C>::from(**b->next_get); }
    return bump(c, b) == Traits<C>::kEnd ? Traits<C>::kEnd : peek(c, b);
}
template <class C> typename Traits<C>::Int put(X64Context& c, Buffer<C>* b, C ch) {
    if (b->room() <= 0) return call_method<typename Traits<C>::Int>(c, b, kOverflow, Traits<C>::from(ch));
    *b->give() = ch;
    return Traits<C>::from(ch);
}
namespace {
template <class C> void set_get(Buffer<C>* b, C* first, C* at, C* end) { *b->first_get = first; *b->next_get = at; *b->count_get = int32_t(end - at); }
template <class C> void set_put(Buffer<C>* b, C* first, C* end) { *b->first_put = first; *b->next_put = first; *b->count_put = int32_t(end - first); }
template <class C> C* get_begin(const Buffer<C>* b) { return *b->first_get; }
template <class C> C* get_end(const Buffer<C>* b) { return *b->next_get + *b->count_get; }
template <class C> C* put_at(const Buffer<C>* b) { return *b->next_put; }
template <class C> C* put_end(const Buffer<C>* b) { return *b->next_put + *b->count_put; }
template <class C> int64_t put_many_call(X64Context& c, Buffer<C>* b, const C* from, int64_t n) { return call_method<int64_t>(c, b, kPutMany, from, n); }

// ---- the virtual functions, when the program's class keeps them
template <class C> Buffer<C>* remove(X64Context& c, Buffer<C>* b, uint32_t flags) { destroy_buffer(c, b); if (flags & 1) crt::release(b); return b; }
template <class C> void nothing(Buffer<C>*) {}
template <class C> void nothing_with(Buffer<C>*, const Locale*) {}
template <class C> typename Traits<C>::Int no_character(Buffer<C>*, typename Traits<C>::Int) { return Traits<C>::kEnd; }
template <class C> typename Traits<C>::Int nothing_more(Buffer<C>*) { return Traits<C>::kEnd; }
template <class C> int64_t none(Buffer<C>*) { return 0; }
template <class C> int32_t zero(Buffer<C>*) { return 0; }
template <class C> typename Traits<C>::Int take_one(X64Context& c, Buffer<C>* b) { return call_method<typename Traits<C>::Int>(c, b, kUnderflow) == Traits<C>::kEnd ? Traits<C>::kEnd : Traits<C>::from(*b->take()); }
template <class C> int64_t get_many(X64Context& c, Buffer<C>* b, C* out, int64_t n) {
    int64_t done = 0;
    while (n > 0) {
        if (const int64_t some = std::min(n, b->available()); some > 0) {
            std::memcpy(out, *b->next_get, size_t(some) * sizeof(C));
            out += some; done += some; n -= some;
            *b->count_get -= int32_t(some); *b->next_get += some;
            continue;
        }
        const auto ch = call_method<typename Traits<C>::Int>(c, b, kUflow);
        if (ch == Traits<C>::kEnd) break;
        *out++ = C(ch);
        ++done; --n;
    }
    return done;
}
template <class C> int64_t put_many(X64Context& c, Buffer<C>* b, const C* from, int64_t n) {
    int64_t done = 0;
    while (n > 0) {
        if (const int64_t some = std::min(n, b->room()); some > 0) {
            std::memcpy(*b->next_put, from, size_t(some) * sizeof(C));
            from += some; done += some; n -= some;
            *b->count_put -= int32_t(some); *b->next_put += some;
            continue;
        }
        if (call_method<typename Traits<C>::Int>(c, b, kOverflow, Traits<C>::from(*from)) == Traits<C>::kEnd) break;
        ++from; ++done; --n;
    }
    return done;
}
struct Position { int64_t offset, position; int32_t state, unused; };                // fpos<int>
template <class C> Position* no_offset(Buffer<C>*, Position* out, int64_t, int32_t, int32_t) { *out = {-1, 0, 0, 0}; return out; }
template <class C> Position* no_position(Buffer<C>*, Position* out, const Position*, int32_t) { *out = {-1, 0, 0, 0}; return out; }
template <class C> Buffer<C>* same(Buffer<C>* b, C*, int64_t) { return b; }

template <class C> Buffer<C>* construct(Buffer<C>* b) { construct_buffer(b); return b; }
template <class C> void destroy(X64Context& c, Buffer<C>* b) { destroy_buffer(c, b); }

#define SB_D "@?$basic_streambuf@DU?$char_traits@D@std@@@std@@"
#define SB_W "@?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@"
using D = char; using W = char16_t;
const Export kExports[] = {
    NUE_STL("??0?$basic_streambuf@DU?$char_traits@D@std@@@std@@IEAA@XZ", construct<D>), NUE_STL("??0?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@IEAA@XZ", construct<W>), NUE_STL("??1?$basic_streambuf@DU?$char_traits@D@std@@@std@@UEAA@XZ", destroy<D>),
    NUE_STL("??1?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@UEAA@XZ", destroy<W>), NUE_STL("?_Lock" SB_D "UEAAXXZ", nothing<D>), NUE_STL("?_Lock" SB_W "UEAAXXZ", nothing<W>), NUE_STL("?_Unlock" SB_D "UEAAXXZ", nothing<D>),
    NUE_STL("?_Unlock" SB_W "UEAAXXZ", nothing<W>), {"?_Pninc" SB_D "IEAAPEADXZ", 0, [] { return host<+[](Buffer<D>* b) { return b->give(); }>("basic_streambuf<char>::_Pninc"); }, Status::Done, ""},
    {"?_Pninc" SB_W "IEAAPEA_WXZ", 0, [] { return host<+[](Buffer<W>* b) { return b->give(); }>("basic_streambuf<wchar_t>::_Pninc"); }, Status::Done, ""}, NUE_STL("?eback" SB_D "IEBAPEADXZ", get_begin<D>), NUE_STL("?egptr" SB_D "IEBAPEADXZ", get_end<D>),
    NUE_STL("?epptr" SB_D "IEBAPEADXZ", put_end<D>), NUE_STL("?pptr" SB_D "IEBAPEADXZ", put_at<D>), NUE_STL("?pptr" SB_W "IEBAPEA_WXZ", put_at<W>), NUE_STL("?imbue" SB_D "MEAAXAEBVlocale@2@@Z", nothing_with<D>), NUE_STL("?imbue" SB_W "MEAAXAEBVlocale@2@@Z", nothing_with<W>),
    NUE_STL("?sbumpc" SB_D "QEAAHXZ", bump<D>), NUE_STL("?sbumpc" SB_W "QEAAGXZ", bump<W>), NUE_STL("?sgetc" SB_D "QEAAHXZ", peek<D>), NUE_STL("?sgetc" SB_W "QEAAGXZ", peek<W>), NUE_STL("?snextc" SB_D "QEAAHXZ", next<D>), NUE_STL("?snextc" SB_W "QEAAGXZ", next<W>),
    NUE_STL("?sputc" SB_D "QEAAHD@Z", put<D>), NUE_STL("?sputc" SB_W "QEAAG_W@Z", put<W>), NUE_STL("?sputn" SB_D "QEAA_JPEBD_J@Z", put_many_call<D>), NUE_STL("?sputn" SB_W "QEAA_JPEB_W_J@Z", put_many_call<W>),
    NUE_STL("?setbuf" SB_D "MEAAPEAV12@PEAD_J@Z", same<D>), NUE_STL("?setbuf" SB_W "MEAAPEAV12@PEA_W_J@Z", same<W>), NUE_STL("?setg" SB_D "IEAAXPEAD00@Z", set_get<D>), NUE_STL("?setg" SB_W "IEAAXPEA_W00@Z", set_get<W>),
    NUE_STL("?setp" SB_D "IEAAXPEAD0@Z", set_put<D>), NUE_STL("?setp" SB_W "IEAAXPEA_W0@Z", set_put<W>), NUE_STL("?showmanyc" SB_D "MEAA_JXZ", none<D>), NUE_STL("?showmanyc" SB_W "MEAA_JXZ", none<W>), NUE_STL("?sync" SB_D "MEAAHXZ", zero<D>),
    NUE_STL("?sync" SB_W "MEAAHXZ", zero<W>), NUE_STL("?uflow" SB_D "MEAAHXZ", take_one<D>), NUE_STL("?uflow" SB_W "MEAAGXZ", take_one<W>), NUE_STL("?xsgetn" SB_D "MEAA_JPEAD_J@Z", get_many<D>), NUE_STL("?xsgetn" SB_W "MEAA_JPEA_W_J@Z", get_many<W>),
    NUE_STL("?xsputn" SB_D "MEAA_JPEBD_J@Z", put_many<D>), NUE_STL("?xsputn" SB_W "MEAA_JPEB_W_J@Z", put_many<W>),
};
}  // namespace

template <class C> const uint64_t* buffer_functions() {
    static const uint64_t* t = cxx::functions(cxx::locator({{sizeof(C) == 1 ? ".?AV?$basic_streambuf@DU?$char_traits@D@std@@@std@@" : ".?AV?$basic_streambuf@_WU?$char_traits@_W@std@@@std@@", 0}}),
        {host<&remove<C>>("basic_streambuf::~basic_streambuf"), host<&nothing<C>>("basic_streambuf::_Lock"), host<&nothing<C>>("basic_streambuf::_Unlock"), host<&no_character<C>>("basic_streambuf::overflow"),
         host<&no_character<C>>("basic_streambuf::pbackfail"), host<&none<C>>("basic_streambuf::showmanyc"), host<&nothing_more<C>>("basic_streambuf::underflow"), host<&take_one<C>>("basic_streambuf::uflow"),
         host<&get_many<C>>("basic_streambuf::xsgetn"), host<&put_many<C>>("basic_streambuf::xsputn"), host<&no_offset<C>>("basic_streambuf::seekoff"), host<&no_position<C>>("basic_streambuf::seekpos"),
         host<&same<C>>("basic_streambuf::setbuf"), host<&zero<C>>("basic_streambuf::sync"), host<&nothing_with<C>>("basic_streambuf::imbue")});
    return t;
}
template <class C> void construct_buffer(Buffer<C>* b) {
    *b = {buffer_functions<C>(), nullptr, nullptr, &b->get_first, &b->put_first, nullptr, nullptr, &b->get_next, &b->put_next, 0, 0, &b->get_count, &b->put_count, static_cast<Locale*>(crt::allocate(16))};
    b->locale->pointer = global_locale();
    hold(b->locale->pointer);
}
template <class C> void destroy_buffer(X64Context& c, Buffer<C>* b) { if (Locale* l = std::exchange(b->locale, nullptr)) { drop(c, l->pointer); crt::release(l); } }

#define INSTANCES(C) \
    template Traits<C>::Int peek<C>(X64Context&, Buffer<C>*); template Traits<C>::Int bump<C>(X64Context&, Buffer<C>*); template Traits<C>::Int next<C>(X64Context&, Buffer<C>*); template Traits<C>::Int put<C>(X64Context&, Buffer<C>*, C); \
    template void construct_buffer<C>(Buffer<C>*); template void destroy_buffer<C>(X64Context&, Buffer<C>*); template const uint64_t* buffer_functions<C>();
INSTANCES(char) INSTANCES(char16_t)
void add_buffers() { add_library(kLibrary, kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::stl
