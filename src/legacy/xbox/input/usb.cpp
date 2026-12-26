#include "nue_legacy/xbox/input/usb.hpp"

namespace nue::legacy::xbox::input {

// package xbox-input
struct Usb::Impl {
    struct Nothing final : Device {
        uint32_t read(uint32_t, uint32_t) override { return 0; }
        void write(uint32_t, uint32_t, uint32_t) override {}
    } controllers[2];
};
Usb::Usb(DeviceHost&, UsbConfig) : impl_(std::make_unique<Impl>()) {}
Usb::~Usb() = default;
Device& Usb::controller(unsigned number) { return impl_->controllers[number & 1]; }

}  // namespace nue::legacy::xbox::input
