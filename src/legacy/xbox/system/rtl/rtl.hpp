// For the files of this folder: what they share, and the list of them. Each add_... provides the exports of one file.
#pragma once
#include "kernel.hpp"

#include <cstdint>
#include <string>

namespace nue::legacy::xbox::system::rtl {

enum : NtStatus {
    kStatusBufferOverflow = NtStatus(0x80000005), kStatusAccessViolation = NtStatus(0xC0000005), kStatusIntegerDivideByZero = NtStatus(0xC0000094),
    kStatusInvalidParameter2 = NtStatus(0xC00000F0),
};

// letters.cpp. The kernel's 8-bit characters are the first 256 of Unicode, not code page 1252; one that has no place there becomes '?'.
uint16_t to_upper(uint16_t character);
uint16_t to_lower(uint16_t character);
inline uint8_t to_byte(uint16_t character) { return character < 256 ? uint8_t(character) : uint8_t('?'); }
inline uint8_t to_upper(uint8_t character) { return to_byte(to_upper(uint16_t(character))); }
inline uint8_t to_lower(uint8_t character) { return to_byte(to_lower(uint16_t(character))); }

inline uint32_t length_of(const uint16_t* text) {           // characters before the zero
    uint32_t n = 0;
    while (text[n]) ++n;
    return n;
}

// conversions.cpp
NtStatus to_unicode(Kernel& k, UnicodeString& destination, const AnsiString& source, bool allocate);

// format_float.cpp: a value without its sign, as %f %e %g of Microsoft's library print it. Nothing of the host's locale is in it.
std::string float_text(double value, char type, int precision, bool alternate);

void add_letters(Exports& e);
void add_ansi_strings(Exports& e);
void add_unicode_strings(Exports& e);
void add_conversions(Exports& e);
void add_integers(Exports& e);
void add_memory(Exports& e);
void add_arithmetic(Exports& e);
void add_time_fields(Exports& e);
void add_status(Exports& e);
void add_critical_sections(Exports& e);
void add_print(Exports& e);

}  // namespace nue::legacy::xbox::system::rtl
