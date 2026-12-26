// COM and the strings of the Windows Runtime, for the parts of the layer that make objects.
#pragma once
#include "nue_legacy/xone/com.hpp"

#include <string>
#include <string_view>

namespace nue::legacy::xone {

// HSTRING: null is the empty text. The functions the title imports work on the same strings.
using HString = struct HStringHeader*;
HString make_string(std::u16string_view text);
HString make_string(std::string_view utf8);
HString share_string(HString s);                               // one more reference (a copy when it belongs to a caller's buffer)
void drop_string(HString s);
std::u16string_view view(HString s);
std::string text_of(HString s);                                // UTF-8

// What CoCreateInstance makes. Without a factory the title gets REGDB_E_CLASSNOTREG and the log says which class it wanted.
using ClassFactory = HResult (*)(X64Context& c, void* outer, const Guid& iid, void** out);
void add_com_class(const Guid& id, ClassFactory factory);
std::string text_of(const Guid& id);

}  // namespace nue::legacy::xone
