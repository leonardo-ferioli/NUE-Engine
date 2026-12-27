// Names as the console has them, one byte for each character in Windows' western code page, and as NUE has them, in UTF-8.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace nue::legacy::xbox::loader {

void append_utf8(std::string& text, uint32_t character);
std::string to_utf8(std::string_view console);
// False: it has a character that the console has no byte for. Text that is not UTF-8 is taken for the console's bytes, so that a title's own path finds its file as it is.
bool to_console(std::string_view text, std::string& console);
// The same for names that differ in case only, as the console's kernel compares them.
std::string folded(std::string_view console);

}  // namespace nue::legacy::xbox::loader
