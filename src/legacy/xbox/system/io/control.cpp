// Control codes: what is asked of a device or of a file system instead of a file. Few programs use them, and those few always the same: how large a sector and a partition are, whether
// the disc is a genuine one, and "this volume has a new file system".
#include "io/files.hpp"
#include "io/irps.hpp"
#include "io/requests.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint32_t kRemovableMedia = 11, kFixedMedia = 12;          // Geometry::MediaType
constexpr uint32_t kMostVerified = 128u << 10;                      // the controller's longest transfer
struct Verify { int64_t StartingOffset; uint32_t Length, Padding; };

NtStatus geometry(Kernel& k, const Volume& v, const Control& c, uint32_t& information) {
    if (c.out_bytes < sizeof(Geometry)) return kStatusBufferTooSmall;
    if (!there(k, {{c.out, uint32_t(sizeof(Geometry))}})) return kStatusAccessViolation;
    const bool disc = v.kind == Volume::Kind::Disc;
    const uint64_t bytes = disc ? v.bytes : k.state<Drives>().partition(0).bytes;           // of the whole disk, whichever partition is asked
    *k.ptr<Geometry>(c.out) = {int64_t(bytes / v.sector), disc ? kRemovableMedia : kFixedMedia, 1, 1, v.sector};
    information = sizeof(Geometry);
    return kStatusSuccess;
}
NtStatus partition(Kernel& k, const Volume& v, const Control& c, uint32_t& information) {
    if (c.out_bytes < sizeof(PartitionInformation)) return kStatusBufferTooSmall;
    if (!there(k, {{c.out, uint32_t(sizeof(PartitionInformation))}})) return kStatusAccessViolation;
    PartitionInformation p{};
    p.StartingOffset = int64_t(v.start);
    p.PartitionLength = int64_t(v.bytes);
    p.PartitionNumber = v.number;
    p.RecognizedPartition = 1;
    *k.ptr<PartitionInformation>(c.out) = p;
    information = sizeof(p);
    return kStatusSuccess;
}
NtStatus verify(Kernel& k, const Volume& v, const Control& c, uint32_t& information) {
    if (c.in_bytes < sizeof(Verify)) return kStatusInfoLengthMismatch;
    if (!there(k, {{c.in, uint32_t(sizeof(Verify))}})) return kStatusAccessViolation;
    const Verify what = *k.ptr<Verify>(c.in);
    if (what.Length > kMostVerified) return kStatusInvalidDeviceRequest;
    if (what.StartingOffset < 0 || uint64_t(what.StartingOffset) + what.Length > v.bytes) return kStatusIoDeviceError;
    information = what.Length;
    return kStatusSuccess;
}
// The start code asks the drive for its page of security (MODE SENSE, page 0x3E) and goes on when the disc in it is one for this console. The page begins behind eight bytes: its number,
// its length, then "in the game's part of the disc", "a disc for the console" and "answered".
NtStatus authentication(Kernel& k, const Control& c, uint32_t& information) {
    constexpr uint32_t kFlags = 10;
    if (c.in_bytes < sizeof(ScsiPassThrough) || !there(k, {{c.in, uint32_t(sizeof(ScsiPassThrough))}})) return kStatusInvalidParameter;
    ScsiPassThrough& p = *k.ptr<ScsiPassThrough>(c.in);
    if (p.DataLength < kFlags + 3 || !there(k, {{p.DataBuffer, p.DataLength}})) return kStatusInvalidParameter;
    for (uint32_t n = 0; n < 3; ++n) *k.ptr<uint8_t>(p.DataBuffer + kFlags + n) = 1;
    p.Status = 0;
    information = sizeof(ScsiPassThrough);
    return kStatusSuccess;
}

NtStatus unknown(Kernel& k, const Volume& v, uint32_t code) {
    k.log_once("xboxkrnl: the control code " + Kernel::hex(code) + " for " + k.objects.name_of(v.device) + " is not known");
    return kStatusInvalidDeviceRequest;
}
}  // namespace

NtStatus device_control(Kernel& k, Volume& v, const Control& c, uint32_t& information) {
    if (v.kind == Volume::Kind::Disc) {
        switch (c.code) {
            case kCdromGetGeometry: return geometry(k, v, c, information);
            case kCdromCheckVerify: return kStatusSuccess;          // the disc has not been changed
            case kScsiDirect: return authentication(k, c, information);
            default: return unknown(k, v, c.code);
        }
    }
    switch (c.code) {
        case kDiskGetGeometry: return geometry(k, v, c, information);
        case kDiskGetPartition: return partition(k, v, c, information);
        case kDiskVerify: return verify(k, v, c, information);
        case kDiskCheckVerify: return kStatusSuccess;
        default: return unknown(k, v, c.code);
    }
}

namespace {
NtStatus NtDeviceIoControlFile(X86Context& ctx, uint32_t file, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint32_t code, uint32_t in, uint32_t in_bytes, uint32_t out,
                               uint32_t out_bytes) {
    Kernel& k = Kernel::of(ctx);
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, file, event, apc, context, status_block, 0, r); status != kStatusSuccess) return status;
    uint32_t information = 0;
    const NtStatus status = device_control(k, *r->node->volume, {code, in, in_bytes, out, out_bytes}, information);
    return answer(*r, status, information);
}
NtStatus NtFsControlFile(X86Context& ctx, uint32_t file, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint32_t code, uint32_t, uint32_t, uint32_t, uint32_t) {
    Kernel& k = Kernel::of(ctx);
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, file, event, apc, context, status_block, 0, r); status != kStatusSuccess) return status;
    Volume& v = *r->node->volume;
    if (code != kDismountVolume || v.kind == Volume::Kind::Disc) return answer(*r, unknown(k, v, code), 0);
    dismount(k, v);
    return answer(*r, kStatusSuccess, 0);
}

NtStatus IoDismountVolume(X86Context& ctx, uint32_t device) {
    Kernel& k = Kernel::of(ctx);
    if (Volume* const v = k.state<Drives>().of_device(device)) {
        dismount(k, *v);
        return kStatusSuccess;
    }
    const uint32_t driver = k.ptr<DeviceObject>(device)->DriverObject, routine = driver ? k.ptr<DriverObject>(driver)->DismountVolume : 0;
    return routine ? NtStatus(x86::call_guest(ctx, routine, {device})) : kStatusSuccess;    // no file system: nothing is mounted
}
NtStatus IoDismountVolumeByName(X86Context& ctx, Guest<AnsiString> name) {
    Kernel& k = Kernel::of(ctx);
    uint32_t device = 0;
    if (const NtStatus status = k.objects.find_path(k.text(name.address), ObjectType::Device, device); status != kStatusSuccess) return status;
    return IoDismountVolume(ctx, device);
}
}  // namespace

void add_control(Exports& e) {
    NUE_XBOX_EXPORT(e, NtDeviceIoControlFile);
    NUE_XBOX_EXPORT(e, NtFsControlFile);
    NUE_XBOX_EXPORT(e, IoDismountVolume);
    NUE_XBOX_EXPORT(e, IoDismountVolumeByName);
}

}  // namespace nue::legacy::xbox::system::io
