// Runs one of Andrew Church's routines as recompiled code. It tries every instruction of its processor, looks at the results itself, and writes down the ones that are
// wrong; its author ran it on a Wii U (ppc750cl.s) and on a Cell (cell-ppu.s) without a failure. Each record is printed, and known_*.inc has to know it.
#include "guest.h"
#include "achurch/known.hpp"
#include "achurch/routine.hpp"
#include "flow/machine.hpp"
#include "isa/isa.hpp"
#include "nue_test.h"

#include <fstream>
#include <iterator>
#include <map>
#include <set>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;
using nue::legacy::kPageReadWrite;

namespace {
constexpr KnownFailure kKnown[] = {
#include CHURCH_KNOWN
};
constexpr size_t kKnownCount = sizeof kKnown / sizeof kKnown[0] - 1;    // the last line of each file is an end mark

constexpr uint32_t kScratch = 0x02010000, kRecords = 0x02100000, kRecordBytes = 0x00100000;
std::map<uint32_t, uint32_t> g_sprs;
uint64_t g_time = 0x100001000ull;

void set_hooks(PPCHooks<PPCContext>& h) {
    // TEST_SC and TEST_TRAP say what the system has to do: r3 is the level of the call on the Cell (which the hook is not told: 0) and 1 on the others; a trap clears it.
    h.syscall = [](PPCContext& c, uint8_t*) { c.r3.u64 = kChurchCpu == Cpu::Cell ? 0 : 1; };
    h.trap = [](PPCContext& c, uint32_t) { c.r3.u64 = 0; };
    h.timebase = [](PPCContext&) { return g_time += 7; };
    h.mfspr = [](PPCContext&, uint32_t n) { return g_sprs[n]; };
    h.mtspr = [](PPCContext&, uint32_t n, uint32_t v) { g_sprs[n] = v; };
}
[[maybe_unused]] void set_one(PPCRegister& f) { f.f64 = 1; }
[[maybe_unused]] void set_one(PPCFRegister& f) { f.f64 = f.ps1 = 1; }

// How many places try an instruction: calls of `record` and `record2`, which begin alike and look one or two instructions behind their caller.
size_t tried(const std::vector<uint8_t>& code) {
    std::set<uint32_t> recorders;
    for (size_t at = 0; at + 12 <= code.size(); at += 4) {
        const uint32_t second = word_at(code, at + 4);
        if (word_at(code, at) == 0x7D2802A6 && (second == 0x3929FFF8 || second == 0x3929FFF4) && word_at(code, at + 8) == 0x81090000) recorders.insert(uint32_t(at));
    }
    size_t calls = 0;
    for (size_t at = 0; at < code.size(); at += 4) {
        const uint32_t w = word_at(code, at);
        if (w >> 26 == 18 && (w & 3) == 1) calls += recorders.contains(uint32_t(at) + uint32_t(int32_t(w << 6) >> 6 & ~3));
    }
    return recorders.size() == 2 ? calls : 0;
}

void run_the_routine(const std::filesystem::path& folder) {
    static Machine m;
    if (!m.open(folder / "program", guest_module)) { CHECK(!"the guest does not open"); return; }
    set_hooks(m.hooks);
    std::ifstream in(folder / "original.bin", std::ios::binary);
    const std::vector<char> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::vector<uint8_t> code(raw.begin(), raw.end());
    CHECK(code.size() > 0x10000);
    std::memcpy(m.base + kChurchCode, code.data(), code.size());        // what it reads: its tables, and the word of each instruction it writes down
    CHECK(!NUE_FAILED(m.memory->commit(kScratch - 0x10000, 0x30000, kPageReadWrite)));
    CHECK(!NUE_FAILED(m.memory->commit(kRecords, kRecordBytes, kPageReadWrite)));

    set_one(m.ctx.f1);
    ppc_write_fpscr(m.ctx, 0, ~0u);
    int32_t failures = -1;
    try {
        failures = int32_t(m.run(kChurchCode, 0, kScratch, kRecords));
    } catch (const Stopped& s) {
        std::printf("  it stopped: %s %08x %s\n", stop_name(s.why), s.address, s.what.c_str());
    }
    ppc_write_fpscr(m.ctx, 0, ~0u);
    const size_t places = tried(code);
    std::printf("  %zu places try an instruction; the routine says %d\n", places, failures);
    CHECK(places > 1500);
    if (failures < 0) { CHECK(!"the routine did not get through its first instructions, or stopped"); return; }
    CHECK(uint32_t(failures) < kRecordBytes / 32);

    const auto word = [&](uint32_t address) { return ppc_load_frame<uint32_t>(m.base, address); };
    std::set<uint32_t> found, refused;
    int unexpected = 0;
    bool before = false;                                                // the record before was in the list
    for (int32_t n = 0; n < failures && uint32_t(n) * 32 < kRecordBytes; ++n) {
        const uint32_t record = kRecords + uint32_t(n) * 32, w = word(record), at = word(record + 4) - kChurchCode;
        if (w == 0 && word(record + 4) == 0 && before) {                // one of the tests of mtocrf looks twice and writes down once
            std::printf("  an empty record: what came before it failed in two ways\n");
            continue;
        }
        const tool::Insn i = tool::decode(w, kChurchCode + at, tool::profile(kChurchCpu));
        const KnownFailure* known = nullptr;
        for (size_t k = 0; k < kKnownCount; ++k) if (kKnown[k].here() && kKnown[k].at == at && kKnown[k].word == w) known = &kKnown[k];
        before = known != nullptr;
        if (!found.insert(at).second && known) continue;                // one place in a loop
        if (i.op == tool::Op::invalid) refused.insert(at);
        unexpected += !known;
        std::printf("  %s {0x%05X, 0x%08X} %-32s %08X %08X %08X %08X %08X %08X%s%s\n", known ? "known  " : "FAILURE", at, w, text(i).c_str(), word(record + 8), word(record + 12),
                    word(record + 16), word(record + 20), word(record + 24), word(record + 28), known ? ": " : "", known ? text_of(known->why) : "");
    }
    int gone = 0;
    for (size_t k = 0; k < kKnownCount; ++k)
        if (kKnown[k].here() && !found.contains(kKnown[k].at)) { ++gone; std::printf("  {0x%05X, 0x%08X} is in the list of known failures and does not fail\n", kKnown[k].at, kKnown[k].word); }
    std::printf("  %zu places fail, %zu of them words the recompiler refuses; %d are not in the list, %d in the list do not fail\n", found.size(), refused.size(), unexpected, gone);
    CHECK_EQ(unexpected, 0);
    CHECK_EQ(gone, 0);
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc != 2) return 2;
    run_the_routine(argv[1]);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
