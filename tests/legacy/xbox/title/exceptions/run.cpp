#include "guest.h"

#include "legacy/xbox/title/title.hpp"

#include <map>

namespace {
constexpr uint32_t kAny = 0xE0000003;                       // as in tests/legacy/x86/exceptions/guest.hpp

struct Run : xbox_test::Title {
    std::map<std::string, uint32_t> labels;
    uint32_t reason = 0;

    Run() : Title({.on_exit = [this](uint32_t r, const std::string&) { reason = r; }}) {}
    bool begin(const std::string& folder, uint32_t which) {
        if (!open(folder, guest_module)) return false;
        std::ifstream in(folder + "/labels.txt");
        std::string name;
        for (uint32_t address; in >> std::hex >> address >> name;) labels[name] = address;
        word("case") = which;
        return true;
    }
    uint32_t& word(const std::string& name, uint32_t offset = 0) { return *bridge.memory().ptr<uint32_t>(labels.at(name) + offset); }
    std::string address(const std::string& name) const {
        char text[16];
        std::snprintf(text, sizeof(text), "%08X", unsigned(labels.at(name)));
        return text;
    }
};

void taken(Run& t) {
    CHECK_EQ(t.run(), 0);
    CHECK_EQ(t.reason, 2u);
    static constexpr struct { const char* what; uint32_t result; } kResults[] = {
        {"__except takes it", 105}, {"a filter goes on", 7}, {"__finally in __finally", kAny}, {"__finally without an exception", 0}, {"__except in a loop", 50},
        {"__except in the second of three activations", 1011}, {"__try in a __finally block", 0x42}, {"a divide", uint32_t(-14)}, {"a divide by zero", 0xFFFFFFFF},
        {"a divisor repaired", 20}, {"a divide passed over", 100}, {"a breakpoint", 42}, {"a status", 0xC000009B},
        {"no throw", 1000}, {"catch (...)", 1021}, {"a throw from the function that caught", 5021}, {"a throw from a catch block", 5107}, {"an object that is destroyed", 5003},
        {"catch in a loop", 100}, {"catch in catch", 15 + 3 + 0x1234},
        {"longjmp", 0x0B10}, {"longjmp to the second of three activations", 1333}, {"longjmp in a loop", 50}, {"longjmp in an __except block", 15}, {"who called", 3}};
    uint32_t n = 0;
    for (const auto& r : kResults) {
        const uint32_t got = t.word("results", 4 * n++);
        CHECK_EQ(got, r.result);
        if (got != r.result) std::printf("  %s\n", r.what);
    }
    // The order in which blocks and filters ran, over all of them
    const std::vector<uint32_t> wanted = {5, 3, 2, 1, 9, /**/ 3, 2, 1, /**/ 0, 1, /**/ 6, 2, 3, 9, /**/ 1, /**/ 1, /**/ 1, /**/ 7};
    std::vector<uint32_t> log;
    for (uint32_t i = 0; i < t.word("log.count") && i < 64; ++i) log.push_back(t.word("log", 4 * i));
    CHECK(log == wanted);
    if (log != wanted) { for (const uint32_t v : log) std::printf(" %u", unsigned(v)); std::printf("\n"); }

    CHECK_EQ(t.word("fault"), 0xC0000094u);
    CHECK_EQ(t.word("fault", 4), t.labels.at("divide.at"));
    const uint32_t inner = t.labels.at("looks.inner.back"), outer = t.labels.at("looks.outer.back"), first = t.labels.at("main.looks.back");
    CHECK(t.word("trace") == inner && t.word("trace", 4) == outer && t.word("trace", 8) == first);
    CHECK(t.word("callers") == outer && t.word("callers", 4) == first);
    CHECK_EQ(t.word("captured", 0x224), outer);
}

void unhandled(Run& t) {
    CHECK_EQ(t.run(), -1);
    CHECK_EQ(t.reason, 0u);
    CHECK(t.error.find(t.address("raise_exception.back") + ": exception E0000009: no handler takes it") != std::string::npos);
    CHECK(t.error.find(t.address("main.unhandled.back")) != std::string::npos);
    CHECK(t.said("handler " + t.address("block_handler")));
    CHECK(t.said("exception E0000009 at " + t.address("raise_exception.back")));
}

void bug_check(Run& t) {
    CHECK_EQ(t.run(), -1);
    CHECK(t.error.find("bug check 0000DEAD (00000001, 00000002, 00000003, 00000004)") != std::string::npos);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    static constexpr struct { const char* name; void (*check)(Run&); } kCases[] = {{"taken", taken}, {"unhandled", unhandled}, {"bug_check", bug_check}};
    for (uint32_t n = 0; n < 3; ++n) {
        if (std::string(argv[2]) != kCases[n].name) continue;
        Run t;
        if (!t.begin(argv[1], n)) return 1;
        kCases[n].check(t);
        return xbox_test::result();
    }
    return 2;
}
