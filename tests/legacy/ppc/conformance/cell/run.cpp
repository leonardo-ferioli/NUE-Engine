// The Cell's recompiled integer and floating-point instructions against known answers after ps3recomp, a recompiler of PlayStation 3 programs: rules that others wrote.
#include "guest.h"
#include "conformance/cell/answers.hpp"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"

#include <map>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::test;

namespace {
PPCFunctionTable* g_table;
uint8_t g_no_memory[16];

// Answers that are not taken as they are, with what is expected in their place.
struct Difference { const char* text; uint64_t operand, instead; const char* why; int count; };
Difference g_accepted[] = {
    {"frsp f3, f4", ps3recomp_rules::kNaNA, 0x7FF8000000000000ull, "of a NaN the first 35 bits go to the result and the other 29 are 0 (Book I, appendix, Floating-Point Round to "
        "Single-Precision Model); ps3recomp keeps all of them", 0},
};

PPCCRRegister& cr_field(PPCContext& c, uint32_t n) {
    PPCCRRegister* const fields[8] = {&c.cr0, &c.cr1, &c.cr2, &c.cr3, &c.cr4, &c.cr5, &c.cr6, &c.cr7};
    return *fields[n];
}

TEST_CASE(against_known_answers) {
    static PPCContext c;
    ppc_clear(c, *g_table);
    std::map<std::string, uint32_t> functions;
    size_t integers = 0, reals = 0, open = 0;
    int shown = 0;
    for (const Answer& a : cell_answers()) {
        const uint32_t address = functions.emplace(a.text, 0x10000 + uint32_t(functions.size()) * 8).first->second;
        CHECK(g_table->find(address) != g_table->miss());
        for (int n = 0; n < 32; ++n) { c.r[n].u64 = 0x1111111111111111ull * uint64_t(n & 15); c.f[n].u64 = 0x4010000000000000ull + uint64_t(n); }
        if (a.floating) {
            c.f4.u64 = a.r3;
            c.f5.u64 = a.r4;
            c.f6.u64 = a.r5;
        } else {
            c.r3.u64 = a.r3;
            c.r4.u64 = a.r4;
            c.r5.u64 = a.r5;
        }
        c.xer.set(a.ca_before << 29);
        for (uint32_t n = 0; n < 8; ++n) cr_field(c, n).set(a.cr_before >> (28 - 4 * n));
        ppc_call(c, g_no_memory, address);

        uint64_t want = a.want;
        for (Difference& d : g_accepted) if (a.text == d.text && a.r3 == d.operand && want != d.instead) { want = d.instead; ++d.count; }
        uint32_t cr = 0;
        for (uint32_t n = 0; n < 8; ++n) cr |= cr_field(c, n).get() << (28 - 4 * n);
        const uint64_t found = a.floating ? c.f3.u64 : c.r3.u64;
        const uint32_t cr_want = a.cr_mask ? a.cr : a.cr_before, cr_mask = a.cr_mask ? a.cr_mask : ~0u;        // an instruction that is not about CR leaves it alone
        const bool value = a.mask == 0 || ((found ^ want) & a.mask) == 0, carry = a.ca < 0 ? c.xer.ca == a.ca_before : c.xer.ca == uint32_t(a.ca), condition = ((cr ^ cr_want) & cr_mask) == 0;
        ++(a.floating ? reals : integers);
        open += a.mask == 0 && a.cr_mask == 0;
        ++nue_test::checks();
        if (value && carry && condition) continue;
        ++nue_test::failures();
        if (++shown > 40) continue;
        std::printf("  FAIL %s of %016llx %016llx %016llx, CA %u: %016llx and not %016llx (mask %016llx), CA %u and not %d, CR %08x and not %08x (mask %08x)\n", a.text.c_str(),
                    (unsigned long long)a.r3, (unsigned long long)a.r4, (unsigned long long)a.r5, a.ca_before, (unsigned long long)found, (unsigned long long)want, (unsigned long long)a.mask,
                    unsigned(c.xer.ca), a.ca, cr, cr_want, cr_mask);
    }
    std::printf("  %zu instructions, %zu integer answers, %zu floating-point answers, %zu of them open\n", functions.size(), integers, reals, open);
    CHECK(functions.size() > 100 && integers > 3000 && reals > 450);
    for (const Difference& d : g_accepted) {
        std::printf("  %d times: %s, %s\n", d.count, d.text, d.why);
        CHECK(d.count > 0);
    }
}
}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Program program;
    std::string error;
    if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    PPCFunctionTable table(ppc_miss(static_cast<const PPCContext*>(nullptr)));
    ppc_add_module(table, guest_module);
    g_table = &table;
    CHECK_EQ(guest_module.code_hash, code_hash(program));
    RUN(against_known_answers);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
