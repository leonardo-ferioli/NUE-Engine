// What a title says about a file that the host has no place for, or would show differently: the console's attributes, and dates that the title set itself. They are lines of a text
// file beside the partition's folder. A file that something else has changed since then is not the one they were about: its date on the host tells.
#pragma once
#include "io/volume.hpp"

namespace nue::legacy::xbox::system::io {

struct Mark { uint32_t attributes = 0; int64_t creation = 0, access = 0, write = 0, host_ms = 0; };
struct Marks {
    std::map<std::string, Mark> files;                              // by path in lower case
    uint32_t serial = 0;                                            // of the volume, when a title formatted it; 0: ours
};

Marks& marks_of(Volume& v);                                         // reads them the first time
void save_marks(Volume& v);
const Mark* mark_of(Volume& v, std::string_view path, bool directory, int64_t host_ms);     // null: there is none that holds
void keep_mark(Node& node);                                         // what the node says now, for a file that is closed on the host
void drop_marks(Volume& v, std::string_view path);                  // of a file, or a directory with all in it
void move_marks(Volume& v, std::string_view from, std::string_view to);

}  // namespace nue::legacy::xbox::system::io
