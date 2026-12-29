// Two overlays for one address, each recompiled on its own: the machine finds out by the bytes which one is there, however they arrive, and does not run code that is not in memory any more.
#include "ps1_bridge_first.h"
#include "ps1_bridge_second.h"

#include "bridge_support.hpp"

using namespace bridge_test;

namespace {
constexpr uint32_t kPlace = 0x80100000, kStaging = 0x80150000;

struct Loader : Console {
    std::vector<uint8_t> first = load_program(NUE_GUEST_DIR_ps1_bridge_first "/ps1_bridge_first.nmp").sections[0].bytes;
    std::vector<uint8_t> second = load_program(NUE_GUEST_DIR_ps1_bridge_second "/ps1_bridge_second.nmp").sections[0].bytes;
    Loader() {
        machine.add_overlays(ps1_bridge_first_module);
        machine.add_overlays(ps1_bridge_second_module);
        machine.functions().set(0xA0, &flush);
    }
    bool load(const std::vector<uint8_t>& bytes) { put(kPlace, bytes); return machine.code_written(kPlace, uint32_t(bytes.size())); }
    // The kernel's table A, of which the guest uses function 44h
    static void flush(Context& ctx, uint8_t*) {
        CHECK_EQ(mips::lo32(ctx.r[9]), 0x44u);
        mips::service<Machine>(ctx, ps1::kMachine).code_written(0, ps1::kRamBytes);
        ctx.pc = mips::lo32(ctx.r[31]);
    }
};
}  // namespace

TEST_CASE(sector_by_sector) {
    Loader c;
    CHECK(!c.machine.functions().find(kPlace));
    const uint32_t half = uint32_t(c.first.size() / 8 * 4);
    std::memcpy(c.machine.memory(0x100000, half), c.first.data(), half);     // as a transfer does it: Bus::memory, then Bus::wrote_code
    c.machine.wrote_code(0x100000, half);
    CHECK(!c.machine.functions().find(kPlace));
    std::memcpy(c.machine.memory(0x100000 + half, uint32_t(c.first.size()) - half), c.first.data() + half, c.first.size() - half);
    c.machine.wrote_code(0x100000 + half, uint32_t(c.first.size()) - half);
    CHECK(c.machine.functions().find(kPlace) != nullptr);
    CHECK_EQ(c.call("in_overlay", 1), 101u);
}

TEST_CASE(swapped_under_the_program) {
    Loader c;
    c.put(kStaging, c.first);
    c.put(kStaging + 0x1000, c.second);
    const uint32_t sizes[2] = {uint32_t(c.first.size()), uint32_t(c.second.size())};
    for (unsigned n = 0; n < 6; ++n) {                                       // the guest copies one over the other, flushes the cache through the kernel and calls it
        const unsigned which = n & 1;
        CHECK_EQ(c.call("swap_and_call", n, kStaging + 0x1000 * which, sizes[which], 1), which ? 2 * (n + 1000) : n + 100);
        CHECK_EQ(c.call("in_overlay", 5), which ? 2010u : 105u);
    }
    // The bytes are the hash's: what the module says of its section is true of what is in memory after loading.
    CHECK(mips::code_hash(c.first.data(), sizes[0]) == ps1_bridge_first_module.sections[0].hash && ps1_bridge_first_module.sections[0].key == 1);
}

TEST_CASE(nobody_says_that_it_was_loaded) {
    Loader c;
    c.put(kStaging, c.second);
    CHECK_EQ(c.call("swap_and_call", 1, kStaging, uint32_t(c.second.size()), 0), 2002u);        // the call finds no function, and then the overlay
    Loader d;                                                                // the same with a stranger's functions gone from the table, but his bytes not known to have changed
    CHECK(d.load(d.first));
    d.put(kPlace, d.second);
    d.machine.functions().remove(kPlace, uint32_t(d.second.size()));
    CHECK_EQ(d.call("in_overlay", 1), 2002u);
}

TEST_CASE(flushed_by_hand) {
    Loader c;
    c.put(kPlace, c.first);
    CHECK(!c.machine.functions().find(kPlace));
    c.call("flush_by_hand");                                                 // no kernel: the program isolates the cache itself
    CHECK(c.machine.functions().find(kPlace) != nullptr);
    CHECK_EQ(c.call("in_overlay", 1), 101u);
}

TEST_CASE(there_before_it_is_known) {
    Console c;
    const std::vector<uint8_t> first = load_program(NUE_GUEST_DIR_ps1_bridge_first "/ps1_bridge_first.nmp").sections[0].bytes;
    c.put(kPlace, first);
    c.machine.add_overlays(ps1_bridge_first_module);
    CHECK_EQ(c.call("in_overlay", 1), 101u);
}

TEST_CASE(its_data_may_change) {
    Loader c;
    CHECK(c.load(c.first));
    CHECK_EQ(c.call("in_overlay", 1), 101u);
    const uint32_t counter = kPlace + uint32_t(c.first.size()) - 4;
    CHECK_EQ(c.word(counter), 1u);
    CHECK(c.machine.code_written(0, ps1::kRamBytes));                        // still there, with other data than it came with
    CHECK_EQ(c.call("in_overlay", 1), 101u);
    CHECK_EQ(c.word(counter), 2u);
    CHECK(c.load(c.first));                                                  // loaded again: fresh data
    CHECK_EQ(c.word(counter), 0u);
    CHECK_EQ(c.call("in_overlay", 1), 101u);
}

TEST_CASE(code_that_is_not_there_any_more) {
    Loader c;
    const uint32_t helper = kPlace + ps1_bridge_first_module.sections[0].entries[1].offset;
    CHECK_EQ(ps1_bridge_first_module.sections[0].entry_count, 2u);
    CHECK(c.load(c.first));
    CHECK(c.machine.functions().find(helper) != nullptr);
    // One function is patched: that one is forgotten, the other stays
    c.word(helper, 0x24040000);
    CHECK(!c.machine.code_written(helper, 4));
    CHECK(!c.machine.functions().find(helper));
    CHECK(c.machine.functions().find(kPlace) != nullptr);
    says(stops([&] { c.machine.call(helper, 1); }), "ps1_bridge_first");
    // Bytes that nobody recompiled over all of it: a call stops, and says what is there and what could have been
    std::vector<uint8_t> stranger(c.first.size(), 0x24);
    CHECK(!c.load(stranger));
    CHECK(!c.machine.functions().find(kPlace));
    const std::string text = stops([&] { c.machine.call(kPlace, 1); });
    says(text, "call to 80100000");
    says(text, "24242424 24242424");
    says(text, "ps1_bridge_first, ps1_bridge_second");
    // And the overlay itself again
    CHECK(c.load(c.first));
    CHECK_EQ(c.call("in_overlay", 1), 101u);
    CHECK(c.machine.functions().find(helper) != nullptr);
}

static void of_the_project(Context& ctx, uint8_t*) {
    mips::set32(ctx.r[2], 77);
    ctx.pc = mips::lo32(ctx.r[31]);
}

TEST_CASE(a_program_that_is_loaded_later) {
    const std::unique_ptr<Machine> owner = make_machine();                   // add_code first, then a kernel that reads the program from the disc
    Machine& m = *owner;
    m.add_code(main_module);
    const mips::Program p = load_program(NUE_GUEST_DIR_ps1_bridge_main "/ps1_bridge_main.nmp");
    const mips::ProgramSection& s = p.sections[0];
    const uint32_t at = ps1::Memory::fold(s.address), size = uint32_t(s.bytes.size());
    std::memcpy(m.memory(at, size), s.bytes.data(), size);
    m.wrote_code(at, size);
    const mips::CodeEntry<Context>& poke = main_module.sections[0].entries[0];
    const mips::CodeEntry<Context>& peek = main_module.sections[0].entries[1];
    CHECK(m.functions().find(s.address + poke.offset) == poke.function);
    m.functions().set(s.address + peek.offset, &of_the_project);             // a function that the project put in the place of the program's
    std::memset(m.memory(at, 64), 0x11, 64);                                 // the program gives its beginning away, as games do with the code that only starts them
    m.wrote_code(at, 64);
    CHECK(!m.functions().find(s.address + poke.offset));
    CHECK_EQ(m.call<uint32_t>(s.address + peek.offset, 0u), 77u);
}

TEST_MAIN_BEGIN
RUN(sector_by_sector);
RUN(swapped_under_the_program);
RUN(nobody_says_that_it_was_loaded);
RUN(flushed_by_hand);
RUN(there_before_it_is_known);
RUN(its_data_may_change);
RUN(code_that_is_not_there_any_more);
RUN(a_program_that_is_loaded_later);
TEST_MAIN_END
