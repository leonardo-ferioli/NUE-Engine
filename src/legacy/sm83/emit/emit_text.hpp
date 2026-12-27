// Small words of the emitter.
#pragma once

#include <string>

namespace nue::legacy::sm83::recomp {

// printf into a string, for a line of code at most.
std::string print(const char* format, ...);

// `text` as part of a comment: a name out of a symbol file can hold anything, and a backslash at the end of a line would take the next one into the comment.
std::string comment(const std::string& text);

}  // namespace nue::legacy::sm83::recomp
