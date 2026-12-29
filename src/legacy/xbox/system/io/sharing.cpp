// Who may open a file while others have it. The counts are in a SHARE_ACCESS, which a driver of the title may keep in its own memory; what each file object asked for is in its bits.
#include "io/files.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint8_t kAnyAccess = kReadBit | kWriteBit | kDeleteBit;

void count(const FileObject& f, ShareAccess& s, int by) {
    if (!(f.Access & kAnyAccess)) return;                           // who only looks at attributes is in nobody's way
    s.OpenCount = uint8_t(s.OpenCount + by);
    const auto add = [&](uint8_t bit, uint8_t& to) { if (f.Access & bit) to = uint8_t(to + by); };
    add(kReadBit, s.Readers);
    add(kWriteBit, s.Writers);
    add(kDeleteBit, s.Deleters);
    add(kSharedReadBit, s.SharedRead);
    add(kSharedWriteBit, s.SharedWrite);
    add(kSharedDeleteBit, s.SharedDelete);
}
}  // namespace

uint8_t access_bits(uint32_t access, uint32_t share) {
    uint8_t bits = access & kSynchronize ? kSynchronizeBit : 0;
    if (access & (kReadData | kExecute)) bits |= kReadBit;
    if (access & (kWriteData | kAppendData)) bits |= kWriteBit;
    if (access & kDelete) bits |= kDeleteBit;
    if (!(bits & kAnyAccess)) return bits;
    if (share & kShareRead) bits |= kSharedReadBit;
    if (share & kShareWrite) bits |= kSharedWriteBit;
    if (share & kShareDelete) bits |= kSharedDeleteBit;
    return bits;
}
NtStatus check_share(FileObject& f, uint32_t access, uint32_t share, ShareAccess& s, bool update) {
    f.Access = uint8_t((f.Access & kDeletePendingBit) | access_bits(access, share));
    if (!(f.Access & kAnyAccess)) return kStatusSuccess;
    const uint8_t n = s.OpenCount;
    const auto wants = [&](uint8_t bit) { return (f.Access & bit) != 0; };
    if (n == 255 || (wants(kReadBit) && s.SharedRead < n) || (wants(kWriteBit) && s.SharedWrite < n) || (wants(kDeleteBit) && s.SharedDelete < n) ||
        (s.Readers && !wants(kSharedReadBit)) || (s.Writers && !wants(kSharedWriteBit)) || (s.Deleters && !wants(kSharedDeleteBit))) return kStatusSharingViolation;
    if (update) count(f, s, 1);
    return kStatusSuccess;
}
void drop_share(const FileObject& f, ShareAccess& s) { count(f, s, -1); }

namespace {
NtStatus IoCheckShareAccess(X86Context& ctx, uint32_t access, uint32_t share, Guest<FileObject> file, Guest<ShareAccess> counts, uint8_t update) {
    Kernel& k = Kernel::of(ctx);
    return check_share(*k.ptr(file), access, share, *k.ptr(counts), update);
}
void IoSetShareAccess(X86Context& ctx, uint32_t access, uint32_t share, Guest<FileObject> file, Guest<ShareAccess> counts) {       // the first who opens it
    Kernel& k = Kernel::of(ctx);
    FileObject& f = *k.ptr(file);
    f.Access = uint8_t((f.Access & kDeletePendingBit) | access_bits(access, share));
    *k.ptr(counts) = {};
    count(f, *k.ptr(counts), 1);
}
void IoRemoveShareAccess(X86Context& ctx, Guest<FileObject> file, Guest<ShareAccess> counts) {
    Kernel& k = Kernel::of(ctx);
    drop_share(*k.ptr(file), *k.ptr(counts));
}
}  // namespace

void add_sharing(Exports& e) {
    NUE_XBOX_EXPORT(e, IoCheckShareAccess);
    NUE_XBOX_EXPORT(e, IoSetShareAccess);
    NUE_XBOX_EXPORT(e, IoRemoveShareAccess);
}

}  // namespace nue::legacy::xbox::system::io
