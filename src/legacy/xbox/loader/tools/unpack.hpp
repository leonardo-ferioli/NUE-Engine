// The parts of nue_xbox_unpack. Each says on the console what it did or what went wrong, and gives the program's exit code: 0, or 1 when something could not be done.
#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

namespace nue::legacy::xbox::loader::tool {

// Writes the program folder of an executable, and says what the executable tells of itself. `from` is its name in messages.
int unpack_program(std::span<const uint8_t> file, const std::string& from, const std::filesystem::path& folder, const std::string& name);

// The executables of a disc: into `folder` when there is one, or when `only` says which; into a folder below it for each when there are several.
int unpack_disc(const std::filesystem::path& image, const std::filesystem::path& folder, const std::string& name, const std::string& only);
int list_disc(const std::filesystem::path& image);
int extract_disc(const std::filesystem::path& image, const std::filesystem::path& folder);

std::string utf8(const std::filesystem::path& path);
std::filesystem::path from_utf8(const std::string& text);

}  // namespace nue::legacy::xbox::loader::tool
