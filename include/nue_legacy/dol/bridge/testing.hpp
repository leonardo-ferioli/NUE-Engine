// A machine for tests of devices: a clock that moves when told, interrupt lines that can be read, plain memory, a bus. No guest, no processor.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"

#include <functional>
#include <map>
#include <vector>

namespace nue::legacy::dol {

class ManualClock final : public Clock {
public:
    explicit ManualClock(uint64_t rate = 40500000) : rate_(rate) {}
    uint64_t now() const override { return now_; }
    uint64_t rate() const override { return rate_; }
    Event at(uint64_t time, std::function<void()> action) override { events_.emplace(std::pair{time, ++last_}, std::move(action)); return last_; }
    void cancel(Event event) override { for (auto e = events_.begin(); e != events_.end(); ++e) if (e->first.second == event) { events_.erase(e); return; } }
    void advance(uint64_t ticks) {
        const uint64_t end = now_ + ticks;
        while (!events_.empty() && events_.begin()->first.first <= end) {
            auto e = events_.extract(events_.begin());
            if (e.key().first > now_) now_ = e.key().first;
            e.mapped()();
        }
        now_ = end;
    }
    size_t waiting() const { return events_.size(); }
private:
    uint64_t rate_, now_ = 0, last_ = 0;
    std::map<std::pair<uint64_t, uint64_t>, std::function<void()>> events_;
};

class RecordedInterrupts final : public InterruptLines {
public:
    void set(Interrupt line, bool level) override {
        const uint32_t bit = 1u << uint32_t(line);
        if (level && !(cause & bit)) ++raised[uint32_t(line)];
        cause = level ? cause | bit : cause & ~bit;
    }
    bool is(Interrupt line) const { return cause >> uint32_t(line) & 1; }
    uint32_t cause = 0;
    uint32_t raised[32] = {};
};

class PlainMemory final : public Memory {
public:
    explicit PlainMemory(uint32_t first = 24u << 20, uint32_t second = 0) : first_(first), second_(second) {}
    uint8_t* at(uint32_t physical, uint32_t bytes) override {
        physical &= 0x3FFFFFFF;
        if (physical < first_.size() && bytes <= first_.size() - physical) return first_.data() + physical;
        if (physical - 0x10000000 < second_.size() && bytes <= second_.size() - (physical - 0x10000000)) return second_.data() + (physical - 0x10000000);
        return nullptr;
    }
private:
    std::vector<uint8_t> first_, second_;
};

class PlainBus final : public Bus {
public:
    void attach(uint32_t physical, uint32_t bytes, Device& device) override { devices_.push_back({physical, bytes, &device}); }
    uint32_t read(uint32_t physical, uint32_t bytes) override { const Range* r = find(physical); return r ? r->device->read(physical - r->first, bytes) : 0; }
    void write(uint32_t physical, uint32_t value, uint32_t bytes) override { if (const Range* r = find(physical)) r->device->write(physical - r->first, value, bytes); }
private:
    struct Range { uint32_t first, bytes; Device* device; };
    const Range* find(uint32_t a) const { for (size_t i = devices_.size(); i-- > 0;) if (a - devices_[i].first < devices_[i].bytes) return &devices_[i]; return nullptr; }
    std::vector<Range> devices_;
};

struct TestMachine {
    explicit TestMachine(bool wii = false) : clock(wii ? 60750000 : 40500000), memory(24u << 20, wii ? 64u << 20 : 0), machine{interrupts, clock, memory} {}
    ManualClock clock;
    RecordedInterrupts interrupts;
    PlainMemory memory;
    PlainBus bus;
    Machine machine;
};

}  // namespace nue::legacy::dol
