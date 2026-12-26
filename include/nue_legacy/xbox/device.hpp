// What a chip of the console and the machine around it ask of each other. The graphics, audio, input and network modules are written against this header only: they
// link neither the bridge nor the kernel, and a test gives them a machine of its own (tests/legacy/xbox/test_machine.hpp).
//
// Threads. The guest runs on one host thread, "the processor". Device::read and write are called there, between two instructions of the guest. A device may have
// threads of its own; what they may call says so below.
#pragma once
#include "nue_legacy/xbox/memory_map.hpp"

#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace nue::legacy::xbox {

// RAM as the chips see it: by physical address. Most of it lies in one piece in the host (the window at 0x80000000), but a page that the game got with
// NtAllocateVirtualMemory lies elsewhere, and the audio processor is given such pages. Reading from any thread is allowed; the game may write at the same time.
class PhysicalMemory {
public:
    PhysicalMemory() = default;
    PhysicalMemory(uint8_t* window, uint32_t bytes) : pages_(bytes / kPage) { for (uint32_t n = 0; n < pages_.size(); ++n) pages_[n] = window + size_t(n) * kPage; }

    uint32_t size() const { return uint32_t(pages_.size()) * kPage; }
    void set_page(uint32_t number, uint8_t* host) { pages_[number] = host; }                    // the bridge, when a page changes its place

    // Addresses wrap at 128 MiB as on the chips' buses. Null when the bytes are not there or not in one piece.
    uint8_t* at(uint32_t physical, uint32_t bytes = 1) const {
        physical &= 0x07FFFFFF;
        const uint32_t first = physical / kPage, last = uint32_t((uint64_t(physical) + (bytes ? bytes - 1 : 0)) / kPage);
        if (last >= pages_.size()) return nullptr;
        for (uint32_t n = first; n < last; ++n) if (pages_[n + 1] != pages_[n] + kPage) return nullptr;
        return pages_[first] + physical % kPage;
    }
    // Any range that is there. False: some of it is not, and nothing was copied.
    bool read(uint32_t physical, void* out, uint32_t bytes) const { return each(physical, bytes, [&](uint8_t* p, uint32_t at, uint32_t n) { std::memcpy(static_cast<uint8_t*>(out) + at, p, n); }); }
    bool write(uint32_t physical, const void* in, uint32_t bytes) const { return each(physical, bytes, [&](uint8_t* p, uint32_t at, uint32_t n) { std::memcpy(p, static_cast<const uint8_t*>(in) + at, n); }); }
    uint32_t read32(uint32_t physical) const { uint32_t v = 0; read(physical, &v, 4); return v; }
    void write32(uint32_t physical, uint32_t v) const { write(physical, &v, 4); }

private:
    template <class F> bool each(uint32_t physical, uint32_t bytes, F&& f) const {
        physical &= 0x07FFFFFF;
        if (uint64_t(physical) + bytes > size()) return false;
        for (uint32_t done = 0; done < bytes;) {
            const uint32_t here = physical + done, n = std::min(kPage - here % kPage, bytes - done);
            f(pages_[here / kPage] + here % kPage, done, n);
            done += n;
        }
        return true;
    }
    std::vector<uint8_t*> pages_;
};

// The machine around a device.
class DeviceHost {
public:
    virtual ~DeviceHost() = default;
    virtual PhysicalMemory& ram() = 0;
    // The device's interrupt line, by level: the console calls the game's routine again as long as it stays asserted. Any thread.
    virtual void set_line(Irq line, bool asserted) = 0;
    virtual uint64_t now() = 0;                                                                 // nanoseconds since the console started. Any thread
    // Calls `f` on the processor when the time has come, between two instructions of the guest. Any thread. With a time in the past: soon.
    virtual void at(uint64_t time, std::function<void()> f) = 0;
    virtual void log(const std::string& text) = 0;                                              // any thread
};

class Device {
public:
    virtual ~Device() = default;
    // `offset` from the device's base address; `bytes` is 1, 2 or 4 and the value is in the low bits.
    virtual uint32_t read(uint32_t offset, uint32_t bytes) = 0;
    virtual void write(uint32_t offset, uint32_t bytes, uint32_t value) = 0;
};

}  // namespace nue::legacy::xbox
