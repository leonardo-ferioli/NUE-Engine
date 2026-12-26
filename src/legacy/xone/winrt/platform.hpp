// vccorlib110: what programs written in C++/CX need besides the compiler. Written from the public header vccorlib.h and from the behaviour of the library that
// comes with Windows programs (tests/legacy/xone/test_vccorlib_windows.cpp compares them); no code of Microsoft's is used. One file per part.
#pragma once
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/winrt.hpp"

namespace nue::legacy::xone::platform {

void add_exceptions(); void add_types(); void add_values(); void add_events(); void add_references(); void add_startup(); void add_numbers();
void add_exports();

// Platform::Object as C++/CX lays it out: these four interfaces, in this order. Each method has the form of the Windows Runtime (a result code) and the
// compiler's own (the value).
struct IObject; struct IPrintable; struct IEquatable; struct IClosable;
inline constexpr Guid kIidPrintable{0xDE0CBAEB, 0x8065, 0x4A45, {0x96, 0xB1, 0xC9, 0xD4, 0x43, 0xF9, 0xBA, 0xB3}}, kIidEquatable{0xDE0CBAEC, 0xE077, 0x4E92, {0x84, 0xBE, 0xC6, 0xD4, 0x8D, 0xCA, 0x30, 0x06}},
    kIidClosable{0x30D5A829, 0x7FA4, 0x4026, {0x83, 0xBB, 0xD7, 0x5B, 0xAE, 0x4E, 0xA9, 0x9E}}, kIidPropertyValue{0x4BD682DD, 0x7554, 0x40E9, {0x9A, 0x9B, 0x82, 0x65, 0x4E, 0xDE, 0x7E, 0x62}};

[[noreturn]] void raise(X64Context& c, HResult why);            // as Platform::Exception, of the class that corresponds to the code
inline void check(X64Context& c, HResult r) { if (r < 0) raise(c, r); }
std::string_view error_text(HResult code);                      // English; empty when there is none
bool equal(X64Context& c, void* a, void* b);                    // Object::Equals
void* make_type(const char16_t* name);                          // Platform::Type

}  // namespace nue::legacy::xone::platform
#define NUE_VCC(exported, function) NUE_XONE_EXPORT_AS("vccorlib110.dll", exported, function, Done, "")
#define NUE_VCC_AS(exported, function, status, note) NUE_XONE_EXPORT_AS("vccorlib110.dll", exported, function, status, note)
