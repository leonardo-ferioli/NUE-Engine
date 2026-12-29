// NtReadFile and NtWriteFile.
//
// A file that was opened for overlapped work answers STATUS_PENDING and the title goes on: the host's I/O threads read, and the end comes back later. That is what streaming in games
// is built on. On a synchronous file the caller waits; a short read is done on the spot, a long one lets the other threads run meanwhile, as the console's disk does.
// Writes go to the host at once, whichever file it is; only their end comes later.
#include "io/files.hpp"
#include "io/requests.hpp"
#include "io/transfer.hpp"

#include "nue/core.h"

#include <algorithm>

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint32_t kShort = 64u << 10;                              // the host has as much of it in its cache as a slice of a thread is worth
constexpr uint64_t kWriteTime = 500'000;                            // of a stepped clock
constexpr uint64_t kFourGigabytes = 1ull << 32;                     // a file of FATX ends there

// Where it begins. LARGE_INTEGERs of -1 with a low part of -2 and -1 are words, not places: here the file's own position, there its end.
bool place_of(const Request& r, const FileObject& f, const int64_t* given, bool write, uint64_t& offset) {
    const bool own = !given || *given == -2;
    if (write && (f.Flags & kAppendOnly || (given && *given == -1))) offset = r.node->size;
    else if (own && r.synchronous) offset = uint64_t(f.CurrentByteOffset);
    else if (own || *given < 0) return false;
    else offset = uint64_t(*given);
    return true;
}

// The whole of it now. What the host has of the pieces is in `done`.
NtStatus at_once(Request& r, bool write, uint64_t offset, uint32_t& done) {
    Kernel& k = r.k;
    done = 0;
    for (const Piece& p : r.pieces) {
        size_t n = 0;
        const nue_result result = write ? nue_file_write_at(r.node->file, offset + done, k.ptr<uint8_t>(p.address), p.bytes, &n)
                                        : nue_file_read_at(r.node->file, offset + done, k.ptr<uint8_t>(p.address), p.bytes, &n);
        done += uint32_t(n);
        if (NUE_FAILED(result) && !(result == NUE_ERR_END_OF_DATA && !write)) {
            k.bridge.log(std::string("xbox: the host could not ") + (write ? "write " : "read ") + host_path(*r.node->volume, r.node->path) + ": " + nue_result_name(result));
            return write && result == NUE_ERR_IO ? kStatusDiskFull : status_of(result);     // most of the time it is that, and titles have words for it
        }
        if (n < p.bytes) break;
    }
    return kStatusSuccess;
}

NtStatus raw(Request& r, bool write, uint64_t offset, uint32_t bytes) {
    Kernel& k = r.k;
    for (const Piece& p : r.pieces) {
        Volume& v = *r.node->volume;
        const NtStatus status = write ? write_raw(k, v, offset, k.ptr<uint8_t>(p.address), p.bytes) : read_raw(k, v, offset, k.ptr<uint8_t>(p.address), p.bytes);
        if (status != kStatusSuccess) return answer(r, status, 0);
        offset += p.bytes;
    }
    return answer(r, kStatusSuccess, bytes);
}
// The first `bytes` of them.
void shorten(std::vector<Piece>& pieces, uint32_t bytes) {
    for (Piece& p : pieces) {
        p.bytes = std::min(p.bytes, bytes);
        bytes -= p.bytes;
    }
}

NtStatus read(const std::shared_ptr<Request>& r, uint64_t offset, uint32_t bytes) {
    Node& node = *r->node;
    if (offset >= node.size) return answer(*r, kStatusEndOfFile, 0);
    if (const NtStatus status = open_host_file(node); status != kStatusSuccess) return answer(*r, status, 0);
    bytes = uint32_t(std::min<uint64_t>(bytes, node.size - offset));
    shorten(r->pieces, bytes);
    if (r->synchronous) r->k.ptr<FileObject>(r->file)->CurrentByteOffset = int64_t(offset + bytes);
    if (!r->synchronous || bytes > kShort) return read_later(r, offset, bytes);
    uint32_t done = 0;
    const NtStatus status = at_once(*r, false, offset, done);
    return answer(*r, status, done);
}
NtStatus write(const std::shared_ptr<Request>& r, uint64_t offset, uint32_t bytes) {
    Node& node = *r->node;
    Kernel& k = r->k;
    const uint64_t end = offset + bytes;
    if (end >= kFourGigabytes) return answer(*r, kStatusDiskFull, 0);
    if (const NtStatus status = open_host_file(node); status != kStatusSuccess) return answer(*r, status, 0);
    if (!node.writable) return answer(*r, kStatusMediaWriteProtected, 0);
    if (end > node.size) {
        if (!take_clusters(k, *node.volume, clusters(node.size), clusters(end))) return answer(*r, kStatusDiskFull, 0);
    }
    settle(k, node);                                                // a read that began before sees what was there before
    uint32_t done = 0;
    const NtStatus status = at_once(*r, true, offset, done);
    const uint64_t size = std::max(node.size, offset + done);
    if (end > node.size) take_clusters(k, *node.volume, clusters(end), clusters(size));     // what the host did not take is free again
    node.size = size;
    node.write = node.access = now(k);
    if (status != kStatusSuccess) return answer(*r, status, 0);
    if (r->synchronous) {
        k.ptr<FileObject>(r->file)->CurrentByteOffset = int64_t(end);
        return answer(*r, status, done);
    }
    r->status = status;
    r->information = done;
    return later(r, kWriteTime);
}

NtStatus NtReadFile(X86Context& ctx, uint32_t file, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint32_t buffer, uint32_t bytes, Guest<int64_t> offset) {
    Kernel& k = Kernel::of(ctx);
    return transfer(k, false, {file, event, apc, context, status_block}, {{buffer, bytes}}, bytes, k.ptr(offset));
}
NtStatus NtWriteFile(X86Context& ctx, uint32_t file, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint32_t buffer, uint32_t bytes, Guest<int64_t> offset) {
    Kernel& k = Kernel::of(ctx);
    return transfer(k, true, {file, event, apc, context, status_block}, {{buffer, bytes}}, bytes, k.ptr(offset));
}
NtStatus NtFlushBuffersFile(X86Context& ctx, uint32_t file, uint32_t status_block) {
    Kernel& k = Kernel::of(ctx);
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, file, 0, 0, 0, status_block, kWriteBit, r); status != kStatusSuccess) return status;
    settle(k, *r->node);
    if (r->node->file && r->node->writable) nue_file_flush(r->node->file);      // to the host, which decides when the disk gets it
    return answer(*r, kStatusSuccess, 0);
}
}  // namespace

NtStatus transfer(Kernel& k, bool write_it, const Caller& c, std::vector<Piece> pieces, uint32_t bytes, const int64_t* given) {
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, c.file, c.event, c.apc, c.context, c.status_block, write_it ? kWriteBit : kReadBit, r); status != kStatusSuccess) return status;
    const FileObject& f = *k.ptr<FileObject>(r->file);
    uint64_t offset = 0;
    if (r->node->directory) return answer(*r, kStatusInvalidDeviceRequest, 0);
    if (!place_of(*r, f, given, write_it, offset)) return answer(*r, kStatusInvalidParameter, 0);
    const uint32_t sector = r->node->volume->sector;
    if (f.Flags & kUnbuffered && (offset % sector || bytes % sector)) return answer(*r, kStatusInvalidParameter, 0);
    if (!bytes) return answer(*r, kStatusSuccess, 0);
    if (!there(k, pieces)) return answer(*r, kStatusAccessViolation, 0);
    r->pieces = std::move(pieces);
    if (r->node->path.empty()) {
        if (r->synchronous) k.ptr<FileObject>(r->file)->CurrentByteOffset = int64_t(offset + bytes);
        return raw(*r, write_it, offset, bytes);
    }
    return write_it ? write(r, offset, bytes) : read(r, offset, bytes);
}

void add_read_write(Exports& e) {
    NUE_XBOX_EXPORT(e, NtReadFile);
    NUE_XBOX_EXPORT(e, NtWriteFile);
    NUE_XBOX_EXPORT(e, NtFlushBuffersFile);
}

}  // namespace nue::legacy::xbox::system::io
