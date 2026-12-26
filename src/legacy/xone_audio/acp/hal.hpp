// The title's connection to the audio processor: commands go in, messages come out, one thread does the work.
#pragma once
#include "acp/flowgraph.hpp"

#include "nue/core.h"

#include <condition_variable>

namespace nue::legacy::xone::audio::acp {

struct IAcpHal;
class Hal final : public Interface<IAcpHal> {
public:
    Hal();
    HResult Connect(uint32_t commands, uint32_t messages);  // room in the queues
    HResult Disconnect();
    HResult SubmitCommand(uint32_t command, uint64_t id, uint32_t when, const void* data, uint32_t flags);
    uint8_t PopMessage(Message* out);
    uint32_t AddRef() { return references_.fetch_add(1) + 1; }
    uint32_t Release();
private:
    enum Kind : uint32_t { kStartGraph = 1, kRegisterMessages = 2, kStartXma = 7, kAdvanceDma = 0x10, kXmaInputFilled = 0x13 };
    struct Command { uint32_t kind; uint64_t id; uint32_t data[2]; };
    ~Hal();
    void work();
    void run(const Command& c);
    std::atomic<uint32_t> references_{1};
    std::mutex mutex_;                                      // of what follows
    std::condition_variable change_;
    std::deque<Command> commands_;
    uint32_t room_ = 0;
    bool connected_ = false, ending_ = false;
    Messages messages_;
    std::unique_ptr<Shape> shape_;                          // while connected, only the thread's
    nue_thread thread_ = nullptr;
};

}  // namespace nue::legacy::xone::audio::acp
