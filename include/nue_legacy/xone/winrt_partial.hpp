// Interfaces of the console that are known only by the places titles call. The rest of the table says so when it is called, instead of running into nothing:
//
//   Interface<IUser>::vtable = vtable_partial<Interface<IUser>, 32, NUE_XONE_IINSPECTABLE(User), Unseen{}, Unseen{}, Unseen{}, &User::get_DisplayInfo>("IUser");
//
// has 32 places: 9 is get_DisplayInfo; 6 to 8, and 10 to 31, answer E_NOTIMPL and write in the log which place it was and who called it.
#pragma once
#include "nue_legacy/xone/com.hpp"

#include <array>

namespace nue::legacy::xone {

struct Unseen {};
void report_unseen(X64Context& c, const char* interface_name, unsigned place);        // once per place and caller

namespace detail {
template <class I, unsigned Place> struct UnseenPlace {
    static inline const char* name = "";
    static void run(X64Context& c) { report_unseen(c, name, Place); c.r[RAX] = uint32_t(E_NotImpl); return_to_guest(c); }
};
template <class I, unsigned Place, auto M> uint64_t partial_place(const char* name) {
    if constexpr (std::is_same_v<std::remove_cv_t<decltype(M)>, Unseen>) { UnseenPlace<I, Place>::name = name; return bridge::add_host(&UnseenPlace<I, Place>::run, name); }
    else return bridge::add_host(&Method<I, M>::run, name);
}
}  // namespace detail

template <class I, unsigned Places, auto... M> const uint64_t* vtable_partial(const char* name) {
    static_assert(sizeof...(M) <= Places);
    static const std::array<uint64_t, Places> table = [&]<size_t... K, size_t... Rest>(std::index_sequence<K...>, std::index_sequence<Rest...>) {
        return std::array<uint64_t, Places>{detail::partial_place<I, unsigned(K), M>(name)..., detail::partial_place<I, unsigned(sizeof...(M) + Rest), Unseen{}>(name)...};
    }(std::make_index_sequence<sizeof...(M)>{}, std::make_index_sequence<Places - sizeof...(M)>{});
    return table.data();
}

}  // namespace nue::legacy::xone
