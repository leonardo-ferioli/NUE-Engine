// What the chip was asked and does not know: counted, and said once in the log. Never a reason to stop.
#pragma once
#include "nue_legacy/xbox/device.hpp"

#include <mutex>
#include <unordered_map>

namespace nue::legacy::xbox::gfx {

class Unknowns {
public:
    explicit Unknowns(DeviceHost& host) : host_(host) {}
    void method(uint32_t klass, uint32_t method);                   // "class 97 method 1234 is not known"
    void access(uint32_t offset, bool write, uint32_t value);       // a register of the chip
    void once(const std::string& text);                             // anything else that is worth a line
    uint64_t count() const;                                         // of everything, repeated ones too

private:
    bool first(uint64_t key);
    DeviceHost& host_;
    mutable std::mutex m_;
    std::unordered_map<uint64_t, uint64_t> counts_;
    std::unordered_map<std::string, uint64_t> texts_;
};

}  // namespace nue::legacy::xbox::gfx
