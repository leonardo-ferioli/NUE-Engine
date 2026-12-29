// The text files that describe a disc: their lines, words and numbers.
#pragma once

#include "bytes.hpp"

namespace nue::legacy::dreamcast {

// False when the file is too long to be one, or has zeros: somebody gave the image itself.
bool read_lines(ByteSource& file, std::vector<std::string>* lines);
// Words between spaces, one in quotes with the spaces inside and without the quotes.
std::vector<std::string> words_of(const std::string& line);
bool number_of(const std::string& word, uint64_t* out);            // decimal, whole word
bool time_of(const std::string& word, uint32_t* frames);           // mm:ss:ff
std::string upper(std::string text);

}  // namespace nue::legacy::dreamcast
