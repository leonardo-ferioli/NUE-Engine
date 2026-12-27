// Files of the output on disk.
#pragma once

#include <set>
#include <string>

namespace nue::legacy::sm83::recomp {

// The first line of every file that the tool writes.
extern const char* const kWritten;

std::string bank_file(const std::string& stem, unsigned bank);     // <stem>.bank_NNN.cpp

// Makes `text` the content of the file. One that has it already is left alone, with its time: a build looks at the ones that changed and at no other.
bool write_file(const std::string& path, const std::string& text);

// Takes away the files of banks that are not in `written`, as far as they are the tool's: a run that finds less code must not leave functions of the last one behind for a port that compiles the whole folder.
void remove_other_banks(const std::string& stem, const std::set<unsigned>& written);

}  // namespace nue::legacy::sm83::recomp
