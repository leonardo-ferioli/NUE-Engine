// What the kernel keeps for everybody: its settings memory, its clocks, locks and lists.
//
//   time.cpp             the variables that count time
//   internals.cpp        two variables with the kernel's own tables
//   settings.hpp         the settings memory; settings_file.cpp keeps what a title saves
//   settings_calls.cpp   ExQueryNonVolatileSetting and its kin
//   read_write_lock.cpp  ExAcquireReadWriteLockShared and its kin
//   interlocked.cpp      64-bit integers and lists that are changed in one piece
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::ex {

void add_time(Kernel& k);
void add_internals(Kernel& k);
void refresh_internals(Kernel& k);                          // once per tick
void add_settings(Exports& e);
void add_locks(Exports& e);
void add_interlocked(Exports& e);

}  // namespace nue::legacy::xbox::system::ex
