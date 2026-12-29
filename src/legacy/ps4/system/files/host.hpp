// What the file functions ask of the machine they run on: NUE's virtual file system, and beside it std::filesystem for what NUE has no word for (rights,
// times, room).
#pragma once
#include "files/paths.hpp"

#include "nue/base.h"

#include <cstdint>

namespace nue::legacy::ps4::system::files {

int32_t errno_of(nue_result failed, int32_t otherwise = 5 /* kEIO */);

// 0 or an errno. `place` lies in a mount that may be written in.
int32_t set_read_only(const Place& place, bool read_only);
int32_t set_times(const Place& place, int64_t modified_ns);              // since 1970. The time of the last reading is not kept
// When it was changed, as finely as the machine keeps it. NUE's own answer is in milliseconds and wavers by one from call to call: a title that compares the
// times of a file which nobody has touched would find it changed. False: it lies in a package of the host program.
bool time_of(const Place& place, int64_t& modified_ns);
struct Room { uint64_t total = 0, free = 0; };
bool room(const Place& place, Room& out);                                // false: the machine does not say (a file inside a package of the host program)

}  // namespace nue::legacy::ps4::system::files
