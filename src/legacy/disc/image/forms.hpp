// The forms an image comes in, each read into a sheet, or into a source of flat sectors that becomes one.
#pragma once

#include "image/sheet.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::disc {

// ---- sheets
// The text alone: files by the names it gives, without sources. Messages name the line.
bool parse_cue(std::string_view text, Sheet* sheet, std::vector<bool>* wave, std::string* error);
struct CcdTrack { uint8_t number = 1, control = 0; int mode = -1; uint32_t first = 0; bool has_pause = false; uint32_t pause = 0; };          // `mode`: 0 audio, 1, 2; -1: the sheet does not say
bool parse_ccd(std::string_view text, std::vector<CcdTrack>* tracks, std::string* error);
// With their files.
bool read_cue(const std::string& path, const OpenOptions& options, Sheet* sheet, std::string* error);
bool read_ccd(const std::string& path, const OpenOptions& options, Sheet* sheet, std::string* error);

// ---- one file with one sector after the other
// Finds out how long a sector is and what it holds. `subchannel` gets the subcode when the file has it between the sectors.
bool read_flat(const std::string& name, std::shared_ptr<Source> source, Sheet* sheet, Subchannel* subchannel, std::string* error);

// ---- what gives flat sectors
bool is_cso(Source& file);
std::unique_ptr<Source> open_cso(std::unique_ptr<Source> file, uint32_t cached_blocks, std::string* error);
// An ISO 9660 image that is not there: the file system is made up, and a file is read when its sectors are.
std::unique_ptr<Source> open_folder(const std::string& path, const OpenOptions& options, std::string* error);

// ---- what is not read
// What a file is that is known and not read here, in words for a message; "" when it is none of those.
std::string name_other_form(Source& file);

}  // namespace nue::legacy::disc
