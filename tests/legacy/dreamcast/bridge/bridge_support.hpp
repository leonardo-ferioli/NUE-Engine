// What the tests of the bridge share: a machine with an interrupt controller and devices of the test, the log, and the ways a program can end badly.
// The "generated" code of these tests is written by hand, exactly as nue_sh_recomp writes it (include/nue_legacy/sh/recomp.h): bridge_code.hpp and the tests themselves.
#pragma once

#define SH_PROFILE ::nue::legacy::sh::Profile::sh4
#include "nue_legacy/dreamcast/bridge/recomp.h"
#include "nue_legacy/sh/recomp.h"

#include "nue/core.h"
#include "nue_legacy/dreamcast/bridge/machine.hpp"
#include "nue_test.h"

#include <cstring>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace nue::legacy::dreamcast::test {

// An interrupt controller with one line for each level: line 9 asks with level 9. A line is an edge: it is taken once.
class Controller final : public sh::InterruptController {
public:
    struct Taken {
        unsigned line;
        uint64_t when;
        bool operator==(const Taken&) const = default;
    };
    explicit Controller(machine::Clock& clock) : clock_(clock) {}
    std::vector<Taken> taken;
    uint32_t waiting = 0;

    void raise(unsigned line) override { waiting |= 1u << line; }
    void lower(unsigned line) override { waiting &= ~(1u << line); }
    sh::Interrupt pending(unsigned) override {
        for (unsigned line = 16; line > 0; --line) if (waiting >> line & 1) return {line, 0x200 + 0x20 * line, line};
        return {};
    }
    void accepted(unsigned, const sh::Interrupt& i) override {
        taken.push_back({i.source, clock_.now()});
        lower(i.source);
    }
private:
    machine::Clock& clock_;
};

// One third as the division gives it now: the last bit tells the rounding. A Dreamcast program rounds towards zero, the host to the nearest.
inline constexpr uint32_t kThirdNearest = 0x3EAAAAABu, kThirdToZero = 0x3EAAAAAAu;
inline uint32_t third() {
    volatile float one = 1.0f, three = 3.0f;
    volatile float quotient = one / three;
    const float value = quotient;
    uint32_t bits;
    std::memcpy(&bits, &value, 4);
    return bits;
}

// Registers that remember what was asked of them, and in which rounding. Reads give a number that only depends on the address.
class Registers : public machine::Device {
public:
    struct Access {
        uint32_t address;
        uint64_t value;
        unsigned bytes;
        bool write;
        bool operator==(const Access&) const = default;
    };
    std::vector<Access> accesses;
    std::vector<uint32_t> thirds;
    static uint64_t value_at(uint32_t address, unsigned bytes) { return (address * 0x9E3779B1u) >> (32 - 8 * bytes); }

    uint64_t read(uint32_t address, unsigned bytes) override {
        const uint64_t v = value_at(address, bytes);
        accesses.push_back({address, v, bytes, false});
        thirds.push_back(third());
        return v;
    }
    void write(uint32_t address, uint64_t value, unsigned bytes) override {
        accesses.push_back({address, value, bytes, true});
        thirds.push_back(third());
    }
};

// A device that takes whole blocks, as the tile accelerator does. Its registers read as the number of blocks so far.
class Stream final : public machine::Device {
public:
    struct Block { uint32_t address; std::vector<uint8_t> bytes; };
    std::vector<Block> blocks;
    std::vector<uint32_t> thirds;
    std::function<void()> taken;

    uint64_t read(uint32_t, unsigned) override { return blocks.size(); }
    void write(uint32_t, uint64_t, unsigned) override { ++single; }
    void write_block(uint32_t address, const uint8_t* bytes, uint32_t count, bool) override {
        blocks.push_back({address, std::vector<uint8_t>(bytes, bytes + count)});
        thirds.push_back(third());
        if (taken) taken();
    }
    unsigned single = 0;
};

// An event that goes away with the test.
class Alarm {
public:
    Alarm(machine::Clock& clock, std::function<void(uint64_t when)> action) : clock_(clock), event_(std::move(action)) {}
    ~Alarm() { clock_.cancel(event_); }
    void at(uint64_t when) { clock_.at(event_, when); }
private:
    machine::Clock& clock_;
    machine::Event event_;
};

// What the bridge writes to the log while this lives.
class Log {
public:
    Log() {
        nue_log_sink_desc d;
        NUE_STRUCT_INIT(&d);
        d.kind = NUE_LOG_SINK_CALLBACK;
        d.min_level = NUE_LOG_TRACE;
        d.callback = &Log::line;
        d.userdata = this;
        nue_log_add_sink(&d, &id_);
    }
    ~Log() { nue_log_remove_sink(id_); }
    Log(const Log&) = delete;
    Log& operator=(const Log&) = delete;
    std::vector<std::string> lines;
    unsigned count(const char* part) const {
        unsigned n = 0;
        for (const std::string& l : lines) n += l.find(part) != std::string::npos;
        return n;
    }
private:
    static void NUE_CALL line(void* user, const nue_log_record* record) { if (std::strcmp(record->tag, "dreamcast.bridge") == 0) static_cast<Log*>(user)->lines.push_back(record->message); }
    nue_log_sink_id id_ = 0;
};

// machine::fatal must not return: here it throws, and the text is the result. Empty: nothing was wrong.
template <class Action> inline std::string fatal_text(Action&& action) {
    machine::set_fatal_handler([](const char* text) { throw std::runtime_error(text); });
    std::string text;
    try { action(); } catch (const std::runtime_error& e) { text = e.what(); }
    machine::set_fatal_handler(nullptr);
    return text;
}
inline bool holds(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

struct Console {
    std::unique_ptr<Machine> unit = make();
    Controller lines{unit->clock()};

    Console() { unit->set_interrupts(&lines); }
    Machine* operator->() { return unit.get(); }
    Context& ctx() { return unit->context(); }
    // As if the program had opened its interrupts: privileged, not blocked, `mask` as given.
    void open(unsigned mask = 0) { sh::ops::status::write_sr<sh::Profile::sh4>(ctx(), sh::kSrMd | mask << 4); }
    void add(const sh::CodeSection& section) { unit->functions().add(section); }

    // Main memory from outside, at 0x8C000000.
    uint8_t* at(uint32_t address) { return unit->base() + address; }
    uint32_t word(uint32_t address) { return legacy::machine::load_le<uint32_t>(at(address)); }
    void word(uint32_t address, uint32_t value) { legacy::machine::store_le(at(address), value); }
    // The processor's accesses, as generated code makes them when it does not find main memory by itself.
    uint64_t read(uint32_t address, unsigned bytes) { return static_cast<sh::Host&>(*unit).read(ctx(), address, bytes); }
    void write(uint32_t address, uint64_t value, unsigned bytes) { static_cast<sh::Host&>(*unit).write(ctx(), address, value, bytes); }
    // Devices' accesses.
    legacy::machine::Bus& bus() { return *unit; }

private:
    static std::unique_ptr<Machine> make() {
        std::string error;
        std::unique_ptr<Machine> machine = Machine::create(&error);
        if (!machine) { std::printf("  FAIL %s\n", error.c_str()); std::exit(1); }
        return machine;
    }
};

}  // namespace nue::legacy::dreamcast::test
