// Reading and writing through a descriptor, positions, directory records, and what follows from them: sizes, and getting it all to the disk.
#include "files/descriptors.hpp"
#include "files/functions.hpp"
#include "threads/pthread.hpp"

namespace nue::legacy::ps4::system::files {
namespace {

// `positional`: the caller gave a place in the file, and the position stays where it is.
int64_t move(int32_t d, Way way, const Iovec* pieces, int32_t count, int64_t offset, bool positional) {
    cancellation_point(self());
    const FileRef file = descriptors().get(d);
    if (!file) return -kEBADF;
    if (positional && file->foreign()) return -kESPIPE;
    if (positional && offset < 0) return -kEINVAL;
    const int64_t result = transfer(file, way, pieces, count, positional ? offset : kHere);
    checkpoint(self());
    return result;
}
int64_t move(int32_t d, Way way, void* buffer, uint64_t bytes, int64_t offset, bool positional) {
    const Iovec piece{buffer, bytes};
    return move(d, way, &piece, 1, offset, positional);
}

// Calls `what` with the file behind a number.
template <class F> int64_t with(int32_t d, F what) {
    checkpoint(self());
    const FileRef file = descriptors().get(d);
    return file ? int64_t(what(*file)) : -kEBADF;
}

int64_t move_position(int32_t d, int64_t offset, int32_t whence) { return with(d, [&](File& f) { return f.seek(offset, whence); }); }
int64_t read_entries(int32_t d, void* to, uint64_t bytes, int64_t* base) { return with(d, [&](File& f) { return f.entries(to, bytes, base); }); }
int64_t set_size(int32_t d, int64_t size) { return with(d, [&](File& f) { return size < 0 || !f.writable() ? int64_t(-kEINVAL) : f.truncate(size); }); }
int64_t to_disk(int32_t d) {
    cancellation_point(self());
    return with(d, [](File& f) { return f.sync(); });
}
void all_to_disk() {
    checkpoint(self());
    for (const FileRef& file : descriptors().all()) if (file->writable()) file->sync();
}

void* no_const(const void* p) { return const_cast<void*>(p); }           // an iovec is the same for both ways

}  // namespace

int64_t transfer(const FileRef& file, Way way, const Iovec* pieces, int32_t count, int64_t offset) {
    if (way == Way::Read ? !file->readable() : !file->writable()) return -kEBADF;
    if (count <= 0 || count > kMaxPieces) return -kEINVAL;
    if (!pieces) return -kEFAULT;
    if (const int64_t bytes = bytes_of(pieces, count); bytes < 0) return bytes;
    return way == Way::Read ? file->read(pieces, count, offset) : file->write(pieces, count, offset);
}

int64_t sceKernelRead(int32_t d, void* to, uint64_t bytes) { return kernel_count(move(d, Way::Read, to, bytes, 0, false)); }
int64_t sceKernelWrite(int32_t d, const void* from, uint64_t bytes) { return kernel_count(move(d, Way::Write, no_const(from), bytes, 0, false)); }
int64_t sceKernelPread(int32_t d, void* to, uint64_t bytes, int64_t offset) { return kernel_count(move(d, Way::Read, to, bytes, offset, true)); }
int64_t sceKernelPwrite(int32_t d, const void* from, uint64_t bytes, int64_t offset) {
    return kernel_count(move(d, Way::Write, no_const(from), bytes, offset, true));
}
int64_t sceKernelReadv(int32_t d, const Iovec* pieces, int32_t count) { return kernel_count(move(d, Way::Read, pieces, count, 0, false)); }
int64_t sceKernelWritev(int32_t d, const Iovec* pieces, int32_t count) { return kernel_count(move(d, Way::Write, pieces, count, 0, false)); }
int64_t sceKernelPreadv(int32_t d, const Iovec* pieces, int32_t count, int64_t offset) { return kernel_count(move(d, Way::Read, pieces, count, offset, true)); }
int64_t sceKernelPwritev(int32_t d, const Iovec* pieces, int32_t count, int64_t offset) {
    return kernel_count(move(d, Way::Write, pieces, count, offset, true));
}
int64_t read(int32_t d, void* to, uint64_t bytes) { return posix_count(move(d, Way::Read, to, bytes, 0, false)); }
int64_t write(int32_t d, const void* from, uint64_t bytes) { return posix_count(move(d, Way::Write, no_const(from), bytes, 0, false)); }
int64_t pread(int32_t d, void* to, uint64_t bytes, int64_t offset) { return posix_count(move(d, Way::Read, to, bytes, offset, true)); }
int64_t pwrite(int32_t d, const void* from, uint64_t bytes, int64_t offset) { return posix_count(move(d, Way::Write, no_const(from), bytes, offset, true)); }
int64_t readv(int32_t d, const Iovec* pieces, int32_t count) { return posix_count(move(d, Way::Read, pieces, count, 0, false)); }
int64_t writev(int32_t d, const Iovec* pieces, int32_t count) { return posix_count(move(d, Way::Write, pieces, count, 0, false)); }
int64_t preadv(int32_t d, const Iovec* pieces, int32_t count, int64_t offset) { return posix_count(move(d, Way::Read, pieces, count, offset, true)); }
int64_t pwritev(int32_t d, const Iovec* pieces, int32_t count, int64_t offset) { return posix_count(move(d, Way::Write, pieces, count, offset, true)); }

int64_t sceKernelLseek(int32_t d, int64_t offset, int32_t whence) { return kernel_count(move_position(d, offset, whence)); }
int64_t sceKernelGetdents(int32_t d, void* to, uint64_t bytes) { return kernel_count(read_entries(d, to, bytes, nullptr)); }
int64_t sceKernelGetdirentries(int32_t d, void* to, uint64_t bytes, int64_t* base) { return kernel_count(read_entries(d, to, bytes, base)); }
int32_t sceKernelFtruncate(int32_t d, int64_t size) { return kernel(set_size(d, size)); }
int32_t sceKernelFsync(int32_t d) { return kernel(to_disk(d)); }
int32_t sceKernelSync() { all_to_disk(); return 0; }
int64_t lseek(int32_t d, int64_t offset, int32_t whence) { return posix_count(move_position(d, offset, whence)); }
int64_t getdents(int32_t d, void* to, uint64_t bytes) { return posix_count(read_entries(d, to, bytes, nullptr)); }
int64_t getdirentries(int32_t d, void* to, uint64_t bytes, int64_t* base) { return posix_count(read_entries(d, to, bytes, base)); }
int32_t ftruncate(int32_t d, int64_t size) { return posix(set_size(d, size)); }
int32_t fsync(int32_t d) { return posix(to_disk(d)); }
void sync() { all_to_disk(); }

}  // namespace nue::legacy::ps4::system::files
