// What is installed: one device for the process, as on the console.
#pragma once
#include "nue_legacy/d3d11x/device.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/d3d11x/xone.hpp"
#include "nue_legacy/xone/com.hpp"
#include <atomic>
#include <mutex>

namespace nue::d3d11x::xone {
namespace abi = nue::legacy::xone;

class DeviceObject;
class ContextObject;

struct Session {
    explicit Session(const HostDesc& h);
    ~Session();
    HostDesc host;
    PlacedGpu gpu;
    Device device;
    std::mutex work;                        // whoever makes the renderer work: the immediate context, the DMA contexts, fences, present
    std::atomic<uint64_t> frames{0};
    void pace(uint32_t interval);           // waits until the present before this one has been on the screen for that long
    DeviceObject* device_object = nullptr;  // made with the session, live as long as it
    ContextObject* immediate = nullptr;
private:
    std::atomic<int64_t> last_present_{0};
};
Session* session();                         // null: nothing is installed
Session& live();                            // stops the title if nothing is
void say(const std::string& text);

// A creation that failed: `method` and why (the last text the device logged on this thread). Stops the title, which often does not look at the result; while probing
// it goes on with an object that does nothing.
void refused(const char* method);

}  // namespace nue::d3d11x::xone
