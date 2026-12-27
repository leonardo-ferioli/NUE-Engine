// What the kernel learned of the hard disk when it started. Files are io/'s.
#include "hal/hal.hpp"

namespace nue::legacy::xbox::system::hal {
namespace {
constexpr uint32_t kCachePartitions = 40, kModelNumber = 41, kSerialNumber = 42, kIdeChannel = 357;
constexpr uint32_t kIdeChannelBytes = 264;                  // IDE_CHANNEL_OBJECT: the driver's own, and there is no driver
}  // namespace

void add_disk(Kernel& k) {
    *k.ptr<uint32_t>(k.add_variable(kCachePartitions, 4)) = 3;                  // X:, Y:, Z:
    k.add_text(kModelNumber, "NUE HARD DISK");
    k.add_text(kSerialNumber, "NUE" + k.config.serial);
    k.add_variable(kIdeChannel, kIdeChannelBytes);
}

}  // namespace nue::legacy::xbox::system::hal
