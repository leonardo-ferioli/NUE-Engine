// What the audio processor tells the title.
#pragma once
#include "acp/contexts.hpp"

#include <deque>
#include <mutex>

namespace nue::legacy::xone::audio::acp {

#pragma pack(push, 4)
struct Message {
    enum Type : uint32_t { kGraphCompleted = 2, kSrcBlocked = 4, kDmaBlocked = 8, kCommandCompleted = 0x10, kGraphTerminated = 0x20, kError = 0x40, kDisconnected = 0x80 };
    uint32_t type = 0, dropped = 0;                         // messages lost before this one, because nobody took them
    uint32_t number = 0;                                    // context, command or error
    union { uint64_t id; uint32_t more[2]; };

    static Message make(uint32_t type, uint32_t number, uint32_t a = 0, uint32_t b = 0) { Message m; m.type = type; m.number = number; m.more[0] = a; m.more[1] = b; return m; }
    static Message completed() { return make(kGraphCompleted, 0); }
    static Message blocked_src(uint32_t context) { return make(kSrcBlocked, context); }
    static Message blocked_dma(uint32_t context) { return make(kDmaBlocked, context); }
    static Message terminated(uint32_t commands, uint32_t reason) { return make(kGraphTerminated, 0, commands, reason); }
    static Message command(uint32_t command, uint64_t id) { Message m = make(kCommandCompleted, command); m.id = id; return m; }
    Message() : id(0) {}
};
#pragma pack(pop)
static_assert(sizeof(Message) == 20 && offsetof(Message, id) == 12);

class Messages {
public:
    void open(uint32_t room) { std::lock_guard lock(mutex_); room_ = room; queue_.clear(); dropped_ = 0; }
    void want(uint32_t types) { std::lock_guard lock(mutex_); wanted_ = types; }
    void post(Message m) {
        std::lock_guard lock(mutex_);
        if (!(m.type & wanted_)) return;
        if (queue_.size() >= room_) { ++dropped_; return; }
        m.dropped = std::exchange(dropped_, 0);
        queue_.push_back(m);
    }
    bool take(Message& out) { std::lock_guard lock(mutex_); if (queue_.empty()) return false; out = queue_.front(); queue_.pop_front(); return true; }
private:
    std::mutex mutex_;
    std::deque<Message> queue_;
    uint32_t room_ = 0, dropped_ = 0, wanted_ = 0;
};

}  // namespace nue::legacy::xone::audio::acp
