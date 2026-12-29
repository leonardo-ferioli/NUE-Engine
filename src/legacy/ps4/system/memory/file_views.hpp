// Files shown in memory by mmap. The files are another package's (files/): they are reached through the table of functions, by the names a title uses, sceKernelFstat, Pread,
// Pwrite, Dup, Close and Fcntl. A view is a copy in pages of the title's own: a shared one that the title may write into goes back into the file with msync, munmap or another mapping
// over it, and what changes in the file after mmap does not come into the view.
#pragma once
#include <cstdint>

namespace nue::legacy::ps4::system::memory {

// Without the lock of the books, like write_views and close_views (functions.hpp). `offset` in whole pages. An errno.
int32_t map_file(uint64_t* address, uint64_t bytes, uint32_t protection, uint32_t flags, uint64_t alignment, int32_t descriptor, uint64_t offset);

}  // namespace nue::legacy::ps4::system::memory
