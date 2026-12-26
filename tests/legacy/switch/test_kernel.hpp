// A kernel for the tests of one part of the console: events, shared memory and time that the test sets, no threads. The real one is switch/system.
#pragma once
#include "nue_legacy/switch/bridge/service.hpp"

#include <map>

namespace switch_test {

using namespace nue::legacy;

class TestKernel : public nx::Kernel {
public:
    struct Memory final : SharedMemory {
        std::vector<uint8_t> own;
        uint8_t* data() override { return own.data(); }
    };
    struct Signal { bool on = false, by_itself = false; };

    void svc(arm::A64Context& c, uint32_t number) override {
        const auto it = calls.find(number);
        if (it == calls.end()) c.x[0] = 0x4201;
        else it->second(c);
    }
    Event create_event(bool clear_by_itself) override {
        const auto s = std::make_shared<Signal>(Signal{false, clear_by_itself});
        const Event e{next_, next_ + 1};
        signals[e.writable] = signals[e.readable] = s;
        next_ += 2;
        return e;
    }
    void signal(nx::Handle h) override { if (signals.count(h)) { signals[h]->on = true; ++signal_count[h]; } }
    void clear(nx::Handle h) override { if (signals.count(h)) signals[h]->on = false; }
    nx::Handle copy_handle(nx::Handle h) override {
        const nx::Handle n = next_++;
        if (signals.count(h)) signals[n] = signals[h];
        if (memories.count(h)) memories[n] = memories[h];
        return n;
    }
    void close(nx::Handle h) override { signals.erase(h); memories.erase(h); }
    nx::Handle create_shared_memory(uint64_t bytes, bool, std::shared_ptr<SharedMemory>& memory) override {
        const auto m = std::make_shared<Memory>();
        m->own.resize(size_t(bytes));
        m->bytes = bytes;
        memory = memories[next_] = m;
        return next_++;
    }
    bool transfer_memory(nx::Handle h, uint64_t& address, uint64_t& bytes) override {
        const auto it = transfers.find(h);
        if (it == transfers.end()) return false;
        address = it->second.first;
        bytes = it->second.second;
        return true;
    }
    uint64_t ticks() override { return now; }
    void blocking(const std::function<void()>& work) override { work(); }

    uint64_t now = 0;
    std::map<uint32_t, std::function<void(arm::A64Context&)>> calls;
    std::map<nx::Handle, std::shared_ptr<Signal>> signals;
    std::map<nx::Handle, uint32_t> signal_count;
    std::map<nx::Handle, std::shared_ptr<Memory>> memories;
    std::map<nx::Handle, std::pair<uint64_t, uint64_t>> transfers;
private:
    nx::Handle next_ = 0x1000;
};

}  // namespace switch_test
