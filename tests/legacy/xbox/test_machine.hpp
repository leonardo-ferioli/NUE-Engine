// The machine around a chip, for the tests of the graphics, audio, input and network modules: RAM, time that the test moves, interrupt lines it looks at. No bridge, no
// kernel, no guest.
#pragma once
#include "nue_legacy/xbox/device.hpp"

#include <cstdio>
#include <map>
#include <mutex>

namespace xbox_test {

class TestMachine final : public nue::legacy::xbox::DeviceHost {
public:
    explicit TestMachine(uint32_t ram_bytes = 1u << 20) : bytes(ram_bytes), ram_(bytes.data(), ram_bytes) {}
    std::vector<uint8_t> bytes;
    std::vector<std::string> logged;

    nue::legacy::xbox::PhysicalMemory& ram() override { return ram_; }
    void set_line(nue::legacy::xbox::Irq line, bool asserted) override { std::lock_guard<std::mutex> lock(m_); lines_[line] = asserted; if (asserted) ++raised_[line]; }
    uint64_t now() override { std::lock_guard<std::mutex> lock(m_); return now_; }
    void at(uint64_t time, std::function<void()> f) override { std::lock_guard<std::mutex> lock(m_); later_.emplace(time, std::move(f)); }
    void log(const std::string& text) override { std::lock_guard<std::mutex> lock(m_); logged.push_back(text); std::printf("  log: %s\n", text.c_str()); }

    bool line(uint32_t line) { std::lock_guard<std::mutex> lock(m_); return lines_[line]; }
    unsigned raised(uint32_t line) { std::lock_guard<std::mutex> lock(m_); return raised_[line]; }     // how often it went up or was asserted again
    // Lets time pass, and what is due happen in order.
    void advance(uint64_t ns) {
        const uint64_t until = now() + ns;
        for (;;) {
            std::function<void()> f;
            {
                std::lock_guard<std::mutex> lock(m_);
                if (later_.empty() || later_.begin()->first > until) { now_ = until; return; }
                now_ = std::max(now_, later_.begin()->first);
                f = std::move(later_.begin()->second);
                later_.erase(later_.begin());
            }
            f();
        }
    }

private:
    std::mutex m_;
    nue::legacy::xbox::PhysicalMemory ram_;
    std::multimap<uint64_t, std::function<void()>> later_;
    std::map<uint32_t, bool> lines_;
    std::map<uint32_t, unsigned> raised_;
    uint64_t now_ = 0;
};

}  // namespace xbox_test
