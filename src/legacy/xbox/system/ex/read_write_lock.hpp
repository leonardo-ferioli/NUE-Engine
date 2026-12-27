#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

namespace nue::legacy::xbox::system::ex {

// ERWLOCK. LockCount: who has it and who waits for it, minus one. Readers: how many read now, 0 while somebody writes.
struct ReadWriteLock { int32_t LockCount; uint32_t WritersWaiting, ReadersWaiting, Readers; KEvent WriterTurn; KSemaphore ReaderTurn; };
static_assert(sizeof(ReadWriteLock) == 52 && offsetof(ReadWriteLock, WriterTurn) == 16 && offsetof(ReadWriteLock, ReaderTurn) == 32);

}  // namespace nue::legacy::xbox::system::ex
