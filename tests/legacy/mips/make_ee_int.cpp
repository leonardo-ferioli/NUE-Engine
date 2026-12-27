// The guest of test_ee_int: every whole-number instruction that only the Emotion Engine has, each in functions of its own (ee_int_operations.hpp says which), the shift over two registers, 128-bit loads and stores,
// and two loops as programs have them.
#include "mips/ee_int_operations.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;

static void each_operation(Assembler& a) {
    const auto function = [&](const Operation& o, const std::string& ending, Reg d, Reg x, Reg y, unsigned n = 0) {
        a.function(o.name + ending);
        o.append(a, d, x, y, n);
        a.jr(ra);
        a.nop();
    };
    const auto in_the_slot = [&](const Operation& o, const std::string& ending, Reg d, Reg x, Reg y, unsigned n = 0) {
        a.function(o.name + ending);
        a.jr(ra);
        o.append(a, d, x, y, n);
    };
    for (const Operation& o : kOperations) {
        if (o.form == Form::amount) {
            for (unsigned n = 0; n < 32; ++n) function(o, "_by_" + std::to_string(n), v0, a0, zero, n);
            in_the_slot(o, "_to_first", a0, a0, zero, 5);
            function(o, "_to_zero", zero, a0, zero, 5);
            function(o, "_first_zero", v0, zero, zero, 5);
            continue;
        }
        function(o, "", v0, a0, a1);
        const bool result = o.form == Form::two || o.form == Form::one || o.form == Form::from, first = o.form != Form::from, second = o.form == Form::two || o.form == Form::divide;
        if (result && first) in_the_slot(o, "_to_first", a0, a0, a1);
        if (result && second) in_the_slot(o, "_to_second", a1, a0, a1);
        if (result) function(o, "_to_zero", zero, a0, a1);
        if (first) function(o, "_first_zero", v0, zero, a1);
        if (second) function(o, "_second_zero", v0, a0, zero);
    }
}

static void shift_amounts(Assembler& a) {
    a.function("mtsa_mfsa");
    ee::mtsa(a, a0);
    a.jr(ra);
    ee::mfsa(a, v0);
    a.function("mfsa_to_zero");
    ee::mfsa(a, zero);
    a.jr(ra);
    a.nop();
    // sa = $0 or a0, exclusive or n
    for (const int n : {0, 1, 7, 8, 9, 15, 16, 17, -1}) {
        const std::string ending = n < 0 ? "minus_1" : std::to_string(n);
        a.function("mtsab_zero_" + ending);
        ee::mtsab(a, zero, n);
        a.jr(ra);
        ee::mfsa(a, v0);
        a.function("mtsah_zero_" + ending);
        ee::mtsah(a, zero, n);
        a.jr(ra);
        ee::mfsa(a, v0);
        a.function("mtsab_" + ending);
        ee::mtsab(a, a0, n);
        a.jr(ra);
        ee::mfsa(a, v0);
        a.function("mtsah_" + ending);
        ee::mtsah(a, a0, n);
        a.jr(ra);
        ee::mfsa(a, v0);
    }
    a.function("qfsrv");                                         // by what sa holds
    ee::qfsrv(a, v0, a0, a1);
    a.jr(ra);
    a.nop();
    a.function("qfsrv_to_first");
    a.jr(ra);
    ee::qfsrv(a, a0, a0, a1);
    a.function("qfsrv_to_second");
    a.jr(ra);
    ee::qfsrv(a, a1, a0, a1);
    a.function("qfsrv_to_zero");
    ee::qfsrv(a, zero, a0, a1);
    a.jr(ra);
    a.nop();
    a.function("rotate");                                        // v0 = a0 rotated right by a1 bytes
    ee::mtsa(a, a1);
    ee::qfsrv(a, v0, a0, a0);
    a.jr(ra);
    a.nop();
}

static void loads_and_stores(Assembler& a) {
    const auto name = [](const char* what, int offset) { return std::string(what) + (offset < 0 ? "_minus_" : "_") + std::to_string(offset < 0 ? -offset : offset); };
    for (const int offset : {0, 16, -16, 11}) {
        a.function(name("lq", offset));
        ee::lq(a, v0, offset, a0);
        a.jr(ra);
        a.nop();
        a.function(name("sq", offset));
        a.jr(ra);
        ee::sq(a, a1, offset, a0);
    }
    a.function("lq_to_zero");
    ee::lq(a, zero, 0, a0);
    a.jr(ra);
    a.nop();
    a.function("lq_over_its_address");
    a.jr(ra);
    ee::lq(a, a0, 0, a0);
    a.function("sq_zero");
    ee::sq(a, zero, 0, a0);
    a.jr(ra);
    a.nop();
    // A frame as the console's compilers make it: whole registers saved, and gone in between
    a.function("saved_registers");
    a.addiu(sp, sp, -48);
    ee::sq(a, a0, 0, sp);
    ee::sq(a, a1, 16, sp);
    a.sd(ra, 32, sp);
    ee::por(a, a0, zero, zero);
    ee::por(a, a1, zero, zero);
    ee::lq(a, v0, 16, sp);
    ee::lq(a, v1, 0, sp);
    a.ld(ra, 32, sp);
    a.jr(ra);
    a.addiu(sp, sp, 48);
}

static void loops(Assembler& a) {
    // a2 = n quadwords from a1 to a0
    auto next = a.label();
    a.function("copy_quadwords");
    a.bind(next);
    ee::lq(a, t0, 0, a1);
    a.addiu(a1, a1, 16);
    a.addiu(a2, a2, -1);
    ee::sq(a, t0, 0, a0);
    a.bgtz(a2, next);
    a.addiu(a0, a0, 16);
    a.jr(ra);
    a.nop();
    // v0 = sum of x[i] * y[i] over a2 halfwords, a multiple of 8: products added in LO and HI, all lanes together at the end
    auto more = a.label();
    a.function("dot_product");
    ee::pmthi(a, zero);
    ee::pmtlo(a, zero);
    a.bind(more);
    ee::lq(a, t0, 0, a0);
    ee::lq(a, t1, 0, a1);
    a.addiu(a2, a2, -8);
    ee::pmaddh(a, zero, t0, t1);
    a.addiu(a0, a0, 16);
    a.bgtz(a2, more);
    a.addiu(a1, a1, 16);
    ee::pmflo(a, t0);
    ee::pmfhi(a, t1);
    ee::paddw(a, t0, t0, t1);
    ee::pcpyud(a, t1, t0, zero);
    ee::paddw(a, t0, t0, t1);
    ee::pextlw(a, t1, zero, t0);
    ee::pcpyud(a, t1, t1, zero);
    a.jr(ra);
    a.addu(v0, t0, t1);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Assembler a(0x00010000);
    each_operation(a);
    shift_amounts(a);
    loads_and_stores(a);
    loops(a);
    return write_guest(argv[1], "ee_int", a.program(Profile::r5900, "ee_int"), "prefix = \"eei_\"\nchecked_returns = true\ncheckpoints = true\nfiles = 3");
}
