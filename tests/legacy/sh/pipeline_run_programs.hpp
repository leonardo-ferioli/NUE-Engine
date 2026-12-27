// Programs that take each other's place at one address, and a routine that is patched, copied and run somewhere else. PROGRAMS_FILE: the guest's .nshp.
#pragma once

#include "pipeline_machine.hpp"
#include "pipeline_memory.hpp"

using namespace nue::legacy::sh::test;

namespace {

constexpr uint32_t kRam = ram_of(SH_PROFILE);

struct Guest : PipelineMachine {
    Guest() : PipelineMachine(PROGRAMS_FILE, programs_module, kRamBytes, kRam + kStack) {}
    unsigned load(const char* name) {
        const ProgramSection& s = section(name);
        place(s);
        return host.catalogue.changed(s.address, uint32_t(s.bytes.size()));
    }
};

TEST_CASE(programs_at_one_address) {
    Guest g;
    CHECK_EQ(programs_module.section_count, 4u);
    CHECK_EQ(programs_module.entry, g.at("run_loaded"));
    g.call("run_loaded", 5);                                       // nothing was loaded
    CHECK_EQ(g.host.calls_to_nowhere, 1u);
    CHECK_EQ(g.load("one"), 1u);
    CHECK_EQ(g.call("run_loaded", 5), 106u);
    CHECK_EQ(g.call("run_loaded", 5), 107u);                       // it counts in its own bytes
    CHECK_EQ(g.host.catalogue.changed(kRam + kLoaded, 64), 0u);    // and is still the same program when the caches are purged
    CHECK_EQ(g.call("run_loaded", 5), 108u);
    CHECK(g.host.table.find(kRam + kLoaded) == programs_work);
    CHECK_EQ(g.load("two"), 1u);
    CHECK(g.host.table.find(kRam + kLoaded) == programs_two_work); // the name of the section makes the difference
    CHECK_EQ(g.call("run_loaded", 5), 20u);
    CHECK_EQ(g.load("one"), 1u);
    CHECK_EQ(g.call("run_loaded", 5), 106u);
    std::fill_n(g.memory.begin() + kLoaded, 64, uint8_t(0));
    CHECK_EQ(g.host.catalogue.changed(kRam + kLoaded, 64), 0u);
    g.call("run_loaded", 5);
    CHECK_EQ(g.host.calls_to_nowhere, 2u);
}

TEST_CASE(a_routine_that_is_patched_and_copied) {
    Guest g;
    g.call("install", 30);
    CHECK_EQ(g.host.catalogue.changed(kRam + kStub, 12), 1u);      // the literal that was patched is not among the bytes that it is known by
    CHECK_EQ(g.call("run_stub", 5), 35u);
    g.call("install", 40);
    CHECK_EQ(g.host.catalogue.changed(kRam + kStub, 12), 0u);
    CHECK_EQ(g.call("run_stub", 5), 45u);
    CHECK_EQ(g.call("stub", 1), 41u);                              // where it came from it reads its own literal
    CHECK_EQ(g.host.calls_to_nowhere, 0u);
}

TEST_CASE(what_a_program_is_known_by) {
    Guest g;
    for (uint32_t i = 0; i < programs_module.section_count; ++i) {
        const CodeSection& s = programs_module.sections[i];
        if (s.address == kRam + kStub) { CHECK_STR(s.name, "copied"); continue; }          // made by the tool: the program file has only what it is copied from
        const ProgramSection& p = g.section(s.name);
        CHECK(s.address == p.address && s.size == p.bytes.size() && s.resident == p.resident);
        CHECK(s.entry_count > 0 && s.checked_count > 0);
        CHECK_EQ(s.hash, code_hash(p.bytes.data(), s.size, s.checked, s.checked_count));
        CHECK_EQ(s.head, code_hash(p.bytes.data(), s.size, s.checked, s.checked_count, kHeadBytes));
        for (uint32_t e = 1; e < s.entry_count; ++e) CHECK(s.entries[e - 1].offset < s.entries[e].offset);
        for (uint32_t r = 0; r < s.checked_count; ++r) CHECK(s.checked[r].offset + s.checked[r].size <= s.size);
    }
}

}  // namespace

TEST_MAIN_BEGIN
RUN(programs_at_one_address);
RUN(a_routine_that_is_patched_and_copied);
RUN(what_a_program_is_known_by);
TEST_MAIN_END
