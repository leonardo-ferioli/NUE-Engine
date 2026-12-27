// The files of the output.
#pragma once

#include <string>

namespace nue::legacy::sh::recomp {

// The first line of every file that the tool writes.
extern const char* const kWritten;

// Makes `text` the content of the file. One that has it already is left alone, with its time: the compiler looks at the ones that changed and at no other.
bool write_file(const std::string& path, const std::string& text);

// Takes away <stem>.<n>.cpp from the number `n` on, as far as they are the tool's: a run with fewer files must not leave the functions of the last one behind.
void remove_files_from(const std::string& stem, unsigned n);

}  // namespace nue::legacy::sh::recomp
