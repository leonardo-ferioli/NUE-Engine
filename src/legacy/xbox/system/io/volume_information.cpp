// What a volume says of itself: its number, how large it is and how much of it is free, what kind of device and of file system it is.
#include "io/files.hpp"
#include "io/requests.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::io {
namespace {
// The shortest buffer for each class; 0: not one to ask for
constexpr uint8_t kShortest[kVolumeClasses] = {0, sizeof(VolumeInformation), 0, sizeof(SizeInformation), sizeof(DeviceInformation), sizeof(AttributeInformation), 48, 32, 64};
constexpr uint32_t kVolumeRead = uint32_t(offsetof(VolumeInformation, Label)), kUpToName = uint32_t(offsetof(AttributeInformation, Name));
constexpr uint32_t kRemovable = 0x1, kReadOnlyDevice = 0x2;         // DeviceInformation::Characteristics

NtStatus query(Kernel& k, uint32_t file, uint32_t what, uint8_t* to, uint32_t bytes, uint32_t& written) {
    const OpenFile& o = *k.objects.host<OpenFile>(file);
    Volume& v = *o.node->volume;
    if (o.closed) return kStatusFileClosed;
    const bool disc = v.kind == Volume::Kind::Disc;
    if (v.kind == Volume::Kind::Raw && what != kVolumeDevice) return kStatusInvalidDeviceRequest;       // no file system
    switch (what) {
        case kVolume: {                                             // neither the hard disk nor a disc has a label
            const VolumeInformation i{rounded_date(int64_t(k.system_time_at_start)), serial_number(k, v), 0, 0, {}};
            std::memcpy(to, &i, kVolumeRead);
            written = kVolumeRead;
            return kStatusSuccess;
        }
        case kVolumeSize: {
            const SizeInformation i = disc ? SizeInformation{int64_t(v.bytes / v.sector), 0, 1, v.sector}
                                           : SizeInformation{int64_t(all_clusters(v)), int64_t(free_clusters(k, v)), kCluster / v.sector, v.sector};
            std::memcpy(to, &i, sizeof(i));
            written = sizeof(i);
            return kStatusSuccess;
        }
        case kVolumeDevice: {
            const DeviceInformation i{disc ? kDeviceCdRom : kDeviceDisk, disc ? kRemovable | kReadOnlyDevice : 0};
            std::memcpy(to, &i, sizeof(i));
            written = sizeof(i);
            return kStatusSuccess;
        }
        case kVolumeAttribute: {
            const std::string_view name = disc ? "XDVDFS" : "FATX";
            const AttributeInformation i{0, disc ? 255 : int32_t(kFatxName), uint32_t(name.size()), {}};
            std::memcpy(to, &i, kUpToName);
            const uint32_t fits = std::min(uint32_t(name.size()), bytes - kUpToName);
            std::memcpy(to + kUpToName, name.data(), fits);
            written = kUpToName + fits;
            return fits < name.size() ? kStatusBufferOverflow : kStatusSuccess;
        }
        default: return kStatusInvalidParameter;                    // quotas, object numbers: not in these file systems
    }
}

NtStatus check(uint32_t what, uint32_t bytes) { return what >= kVolumeClasses || !kShortest[what] ? kStatusInvalidInfoClass : bytes < kShortest[what] ? kStatusInfoLengthMismatch : kStatusSuccess; }

NtStatus NtQueryVolumeInformationFile(X86Context& ctx, uint32_t handle, uint32_t status_block, uint32_t buffer, uint32_t bytes, uint32_t what) {
    Kernel& k = Kernel::of(ctx);
    if (const NtStatus status = check(what, bytes); status != kStatusSuccess) return status;
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, handle, 0, 0, 0, status_block, what == kVolumeControl ? kReadBit : 0, r); status != kStatusSuccess) return status;
    uint32_t written = 0;
    const NtStatus status = query(k, r->file, what, k.ptr<uint8_t>(buffer), bytes, written);
    return answer(*r, status, written);
}
NtStatus IoQueryVolumeInformation(X86Context& ctx, uint32_t file, uint32_t what, uint32_t bytes, uint32_t buffer, Guest<uint32_t> written) {
    Kernel& k = Kernel::of(ctx);
    if (!k.objects.host<OpenFile>(file) || k.objects.type(file) != ObjectType::File) return kStatusInvalidDeviceRequest;
    if (const NtStatus status = check(what, bytes); status != kStatusSuccess) return status;
    uint32_t n = 0;
    const NtStatus status = query(k, file, what, k.ptr<uint8_t>(buffer), bytes, n);
    if (written) *k.ptr(written) = n;
    return status;
}
}  // namespace

void add_volume_information(Exports& e) {
    NUE_XBOX_EXPORT(e, NtQueryVolumeInformationFile);
    NUE_XBOX_EXPORT(e, IoQueryVolumeInformation);
}

}  // namespace nue::legacy::xbox::system::io
