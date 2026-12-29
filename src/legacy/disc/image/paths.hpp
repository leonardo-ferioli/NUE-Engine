// Names of files on this machine: what a path ends with, and what lies beside it. A path is what nue/storage.h takes: the system's, or "root:name" of NUE's virtual file system.
#pragma once

#include <string>

namespace nue::legacy::disc {

std::string upper(std::string text);                                             // ASCII letters only

std::string folder_of(const std::string& path);                                  // with the separator at its end; "" when the path is a name alone
std::string name_of(const std::string& path);
std::string extension_of(const std::string& path);                               // ".cue", in lower case; "" when there is none
std::string with_extension(const std::string& path, const std::string& extension);

bool file_exists(const std::string& path);                                       // a file, not a folder
// The path of `name` in `folder` (as folder_of gives it), also when the letters there are upper or lower case otherwise. "" when it is not there.
std::string find_beside(const std::string& folder, const std::string& name);

}  // namespace nue::legacy::disc
