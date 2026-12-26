// Runs the title of a test: its file, its recompiled code, the bridge and the kernel, on a clock that gives the same run every time.
#pragma once
#include "nue_legacy/xbox/system/system.hpp"
#include "nue_test.h"

#include <fstream>
#include <iterator>

namespace xbox_test {
using namespace nue::legacy::xbox;

struct Title {
    StepClock clock;
    std::vector<std::string> log;
    Bridge bridge{{.clock = &clock, .log = [this](const std::string& s) { log.push_back(s); std::printf("  title: %s\n", s.c_str()); }}};
    system::System system;
    std::vector<uint8_t> file;
    std::string error;

    explicit Title(system::SystemConfig config = {}) : system(bridge, std::move(config)) {}
    bool open(const std::string& folder, const nue::legacy::x86::X86Module& module) {
        std::ifstream in(folder + "/guest.xbe", std::ios::binary);
        file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        const bool ok = bridge.load(file, module, &error);
        if (!ok) std::printf("cannot load the title: %s\n", error.c_str());
        return ok;
    }
    // The exit code, or -1 and the fault in `error`.
    int run() {
        try { return bridge.run(); } catch (const std::exception& e) { error = e.what(); std::printf("  fault: %s\n", e.what()); return -1; }
    }
    bool said(const std::string& text) const { for (const std::string& s : log) if (s.find(text) != std::string::npos) return true; return false; }
};
inline int result() {
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}

}  // namespace xbox_test
