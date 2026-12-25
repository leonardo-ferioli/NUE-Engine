// Objects whose operations end later (files, sockets): completion through an OVERLAPPED, an event and a completion port.
#pragma once
#include "kernel/kernel.hpp"

#include <deque>

namespace nue::legacy::xone::kernel {

class CompletionPort final : public Object {
public:
    CompletionPort() : Object(Kind::CompletionPort) {}
    void closed() override;
    struct Packet { uint32_t bytes; uint64_t key; void* overlapped; uint32_t error; };
    struct Sleeper { Thread* thread; Packet packet; bool done = false, abandoned = false; };
    std::deque<Packet> packets;                             // everything here: dispatcher() locked
    std::vector<Sleeper*> sleepers;                         // the last one to come is the first to be served, as in Windows
};

class IoObject : public Waitable {
public:
    using Waitable::Waitable;
    bool ready(const Thread*) const override { return signaled; }
    bool signaled = false;                                  // dispatcher() locked; set when an operation ends
    Ref<CompletionPort> port;                               // set once
    uint64_t key = 0;
};

inline constexpr uint64_t kStatusPending = 0x103, kStatusSuccess = 0;
uint64_t status_of(uint32_t error);                         // NTSTATUS kept in OVERLAPPED.Internal
uint32_t error_of(uint64_t status);
// An overlapped operation begins: OVERLAPPED says pending, the event and the object are reset.
void begin_io(IoObject& object, Overlapped& overlapped);
// It ended, on any thread: result in the OVERLAPPED, event (or the object) set, packet queued in the port.
void end_io(IoObject& object, Overlapped& overlapped, uint32_t error, uint32_t bytes);

}  // namespace nue::legacy::xone::kernel
