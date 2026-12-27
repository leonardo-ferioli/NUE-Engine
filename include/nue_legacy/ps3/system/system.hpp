// The kernel (lv2) and the libraries of the system, as tables for the runtime. `create` adds all of them; a port may add its own afterwards.
#pragma once
#include "nue_legacy/ps3/bridge/runtime.hpp"
#include "nue_legacy/ps3/bridge/services.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace nue::legacy::ps3 {

struct SystemDesc {
    std::map<std::string, std::string> mounts;                   // "/dev_bdvd" -> a folder of NUE's virtual file system
    std::string title_id = "NUE000001", user = "00000001";
    uint32_t language = 1;                                       // CELL_SYSUTIL_LANG_*: 1 English (US)
    bool cross_confirms = true;
    std::function<void(std::string_view)> print;                 // what the program writes to its console
};
class System {
public:
    static std::unique_ptr<System> create(Runtime& runtime, const SystemDesc& desc, std::string* error);
    virtual ~System() = default;
    virtual Services& services() = 0;
    virtual void request_exit() = 0;                             // the game gets the system's exit event at its next cellSysutilCheckCallback
};

// Objects of the kernel by their ids: event queues that SPU threads and the raw SPU interrupts end in. For ps3/spu.
class KernelQueues {
public:
    virtual ~KernelQueues() = default;
    virtual int32_t push(uint32_t queue, const Event& event) = 0;
    virtual int32_t pop(uint32_t queue, Event& event, uint64_t timeout_us, bool wait) = 0;   // an SPU thread's receive
    virtual int32_t set_flag(uint32_t event_flag, uint64_t bits) = 0;
    virtual int32_t interrupt(uint32_t tag) = 0;                                             // runs the thread that is attached to the tag
    virtual uint32_t make_interrupt_tag(void* owner) = 0;
};
KernelQueues& kernel_queues();

}  // namespace nue::legacy::ps3
