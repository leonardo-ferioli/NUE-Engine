// NtReadFileScatter and NtWriteFileGather: one run of a file, and a page of memory for each 4 KiB of it. Only without buffering, as the pages go to the disk's controller as they are.
#include "io/files.hpp"
#include "io/transfer.hpp"

#include <algorithm>

namespace nue::legacy::xbox::system::io {
namespace {
NtStatus paged(Kernel& k, bool write, const Caller& c, uint32_t segments, uint32_t bytes, const int64_t* offset) {
    uint32_t file = 0;
    if (const NtStatus status = k.objects.find(c.file, ObjectType::File, file); status != kStatusSuccess) return status;
    if (!(k.ptr<FileObject>(file)->Flags & kUnbuffered)) return kStatusInvalidParameter;
    const uint32_t count = (bytes + kPage - 1) / kPage;
    if (count && !k.memory().mapped(segments, count * 4)) return kStatusAccessViolation;
    std::vector<Piece> pieces;
    for (uint32_t n = 0; n < count; ++n) pieces.push_back({k.ptr<uint32_t>(segments)[n], std::min(kPage, bytes - n * kPage)});
    return transfer(k, write, c, std::move(pieces), bytes, offset);
}
NtStatus NtReadFileScatter(X86Context& ctx, uint32_t file, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint32_t segments, uint32_t bytes, Guest<int64_t> offset) {
    Kernel& k = Kernel::of(ctx);
    return paged(k, false, {file, event, apc, context, status_block}, segments, bytes, k.ptr(offset));
}
NtStatus NtWriteFileGather(X86Context& ctx, uint32_t file, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint32_t segments, uint32_t bytes, Guest<int64_t> offset) {
    Kernel& k = Kernel::of(ctx);
    return paged(k, true, {file, event, apc, context, status_block}, segments, bytes, k.ptr(offset));
}
}  // namespace

void add_scatter(Exports& e) {
    NUE_XBOX_EXPORT(e, NtReadFileScatter);
    NUE_XBOX_EXPORT(e, NtWriteFileGather);
}

}  // namespace nue::legacy::xbox::system::io
