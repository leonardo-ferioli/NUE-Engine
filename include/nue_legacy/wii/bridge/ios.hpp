// IOS, the operating system on the Wii's second processor, as its devices: what a game opens by path and asks through IPC. The registers at 0x0D000000 and the
// requests in memory are the bridge's; wii/system, wii/input and wii/net bring devices.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/ppc/big_endian.hpp"

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::wii {

using dol::Machine;

enum IosError : int32_t {
    kOk = 0, kAccess = -1, kExists = -2, kInvalid = -4, kMax = -5, kNotFound = -6, kQueueFull = -8, kIo = -12, kNoMemory = -22,
    kFsInvalid = -101, kFsAccess = -102, kFsCorrupt = -103, kFsExists = -105, kFsNotFound = -106, kFsTooMany = -107, kFsFull = -108, kFsName = -110, kFsOpen = -111, kFsNotEmpty = -115, kFsBusy = -118,
};

// The answer to one request. It may come at once, later (a disc read), or much later (a button of the console). Calling it twice does nothing.
class IosReply {
public:
    explicit IosReply(std::function<void(int32_t)> send) : send_(std::make_shared<std::function<void(int32_t)>>(std::move(send))) {}
    void operator()(int32_t result) const { if (*send_) { const auto f = std::move(*send_); *send_ = nullptr; f(result); } }
private:
    std::shared_ptr<std::function<void(int32_t)>> send_;
};

struct IosVector { std::span<uint8_t> bytes; };      // of the guest's memory; empty when the game passed no address
// One open file or device. The spans stay valid until the reply. An unknown request answers kInvalid and is written to the log, with its number.
class IosHandle {
public:
    virtual ~IosHandle() = default;
    virtual void read(std::span<uint8_t> to, IosReply reply) { (void)to; reply(kInvalid); }
    virtual void write(std::span<const uint8_t> from, IosReply reply) { (void)from; reply(kInvalid); }
    virtual void seek(int32_t offset, int32_t whence, IosReply reply) { (void)offset; (void)whence; reply(kInvalid); }
    virtual void ioctl(uint32_t request, std::span<const uint8_t> in, std::span<uint8_t> out, IosReply reply) { (void)request; (void)in; (void)out; reply(kInvalid); }
    virtual void ioctlv(uint32_t request, std::span<const IosVector> in, std::span<const IosVector> io, IosReply reply) { (void)request; (void)in; (void)io; reply(kInvalid); }
};
class IosDevice {
public:
    virtual ~IosDevice() = default;
    // `path` is whole ("/dev/di", "/title/00010000/..."). null with an error: it cannot be opened. mode: 1 read, 2 write.
    virtual std::unique_ptr<IosHandle> open(std::string_view path, uint32_t mode, int32_t& error) = 0;
};

class Ios : public dol::Device {
public:
    static std::unique_ptr<Ios> create(Machine machine);
    static constexpr uint32_t kBase = 0x0D000000, kBytes = 0x400;                        // IPC, Hollywood's interrupts and pins
    // The longest prefix wins: "/dev/usb/oh1/57e/305" before "/dev/usb", and "/" for the file system. The device outlives this object.
    virtual void add(std::string prefix, IosDevice& device) = 0;
    // The same calls from host code, without registers: tests, and ports that answer IOS_Open and its family by name.
    virtual int32_t open(std::string_view path, uint32_t mode) = 0;
    virtual IosHandle* handle(int32_t fd) = 0;
    virtual void close(int32_t fd) = 0;
};

}  // namespace nue::legacy::wii
