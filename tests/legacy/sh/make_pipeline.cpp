// Assembles the guests of the pipeline tests (test_pipeline_*.cpp), all in one folder: for both processors
//   pipeline_<p>     one function for each subject (pipeline_guests.hpp)
//   plain_<p>        the first guest again: flat memory, no time, literals read from memory
//   cases_<p>        every instruction, with its choices of registers (pipeline_cases.hpp)
//   programs_<p>     programs that take each other's place, code that a program patches and copies
//   holes_<p>        code that cannot be translated, with allow_unresolved
// and what the tool has to refuse: bad_code.toml, bad_slot.toml, missing_file.toml.
#include "pipeline_cases.hpp"
#include "pipeline_guests.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

static std::string number(uint32_t v) { char t[16]; std::snprintf(t, sizeof t, "0x%08X", unsigned(v)); return t; }
static bool failed = false;
static void save_guest(const std::string& folder, const std::string& name, const Program& p, const std::string& more, const std::string& rest = "") {
    if (!write_guest(folder, name, p, more, rest)) { std::printf("cannot write %s in %s\n", name.c_str(), folder.c_str()); failed = true; }
}
static const char* const kMachine = "runtime_header = \"pipeline_memory.hpp\"\ncheckpoints = true\n";

// Nobody can say where the jump of `spread` goes; how long the function is says at least where its code is.
static Program with_sizes(Program p) {
    for (ProgramFunction& f : p.functions) if (f.name == "spread") f.size = 16;
    return p;
}

static Program pipeline(Profile p, const std::string& name, uint32_t hooked[2]) {
    const uint32_t ram = ram_of(p);
    Assembler a(program_of(p), p);
    first_guest(a);
    slots_guest(a, p);
    returns_guest(a, ram + kWord);
    interrupts_guest(a, p, ram);
    places_guest(a, p, ram, program_of(p) + 0x0E, hooked);
    arithmetic_guest(a);
    return with_sizes(a.program(name));
}

// `main` stays; `one` and `two` are loaded at the same address. The stub of `main` is patched, copied to where the processor looks for its handlers, and runs there.
static Program programs(Profile p, const std::string& name, uint32_t* patched) {
    const uint32_t ram = ram_of(p);
    Assembler a(program_of(p), p);
    const auto stub = a.label(), pool = a.label(), copy = a.label();
    a.function("run_loaded");                                      // (v): whatever program is there
    a.push_pr(); a.literal(ram + kLoaded, r1); a.jsr(r1); a.nop(); a.pop_pr(); a.rts(); a.nop();
    a.function("install");                                         // (v): v goes in the stub's literal, then its 12 bytes go to kStub
    a.literal(pool, r1); a.store(32, r4, r1);
    a.literal(stub, r1); a.literal(ram + kStub, r2); a.mov(3, r3);
    a.bind(copy);
    a.load_inc(32, r1, r0); a.store(32, r0, r2); a.dt(r3); a.bf_s(copy); a.add(4, r2);
    a.rts(); a.nop();
    a.function("run_stub");                                        // (v): v + the number that was installed
    a.literal(ram + kStub, r1); a.jmp(r1); a.nop();
    a.pool();
    a.align(4);
    a.bind(stub);
    a.function("stub");
    a.op(Op::mov_l_pc, r0, 0, 1); a.rts(); a.add(r4, r0); a.nop();
    a.bind(pool);
    a.word(0);
    Program out = a.program(name);
    out.sections[0].name = "main";
    *patched = a.address_of(pool);

    const auto add = [&](const char* section, Assembler& from) {
        Program other = from.program(section);
        other.sections[0].resident = false;
        for (ProgramFunction& f : other.functions) { f.section = uint32_t(out.sections.size()); out.functions.push_back(f); }
        out.sections.push_back(other.sections[0]);
    };
    // Both have a function `work` at the same address, called by nothing that the tool can see. The first counts its calls in its own bytes, behind its code.
    Assembler one(ram + kLoaded, p);
    const auto count = one.label();
    one.function("work");
    one.literal(count, r1); one.load(32, r1, r0); one.add(1, r0); one.store(32, r0, r1); one.rts(); one.add(r4, r0);
    one.pool();
    one.bind(count);
    one.word(100);
    add("one", one);
    Assembler two(ram + kLoaded, p);
    two.function("work");
    two.mov(r4, r0); two.shll2(r0); two.rts(); two.nop();
    two.function("");
    two.rts(); two.mov(2, r0);
    add("two", two);
    return out;
}

static Program holes(Profile p, const std::string& name) {
    Assembler a(program_of(p), p);
    const auto leaves = a.label();
    a.function("runs_into_data");                                  // (v): the word behind the second instruction is none
    a.mov(1, r0); a.add(1, r0); a.half(0); a.rts(); a.nop();
    a.function("bad_slot");                                        // a jump in a delay slot
    const auto l = a.label();
    a.mov(2, r0); a.bra(l); a.rts(); a.nop();
    a.bind(l); a.rts(); a.nop();
    a.function("after_a_call");                                    // the compiler knew that the call does not come back, and put data behind it: no mistake
    a.push_pr(); a.bsr(leaves); a.nop(); a.half(0); a.half(0);
    a.bind(leaves);
    a.function("leaves");
    a.rts(); a.mov(3, r0);
    return a.program(name);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = argv[1];
    for (const Profile p : {Profile::sh2, Profile::sh4}) {
        const std::string which = std::string("_") + profile_name(p);
        uint32_t hooked[2] = {}, patched = 0;
        const Program subjects = pipeline(p, "pipeline" + which, hooked);
        save_guest(folder, "pipeline" + which, subjects, std::string(kMachine) + "files = 2\n",
              "[[hook]]\naddress = " + number(hooked[0]) + "\ntext = \"ctx.r[0] += 100u;\"\n\n[[hook]]\naddress = " + number(hooked[1]) + "\ntext = \"ctx.r[0] += 1000u;\"\n");

        Assembler plain(0x4000, p);
        first_guest(plain);
        slots_guest(plain, p);
        returns_guest(plain, kWord);
        save_guest(folder, "plain" + which, with_sizes(plain.program("plain" + which)), "prefix = \"plain_\"\n", "[[section]]\nname = \"plain" + which + "\"\nliterals_change = true\n");

        save_guest(folder, "cases" + which, cases_program(p, program_of(p), "cases" + which), std::string(kMachine) + "prefix = \"cases_\"\nfiles = 4\n");

        const Program three = programs(p, "programs" + which, &patched);
        const uint32_t stub = patched - 8;
        save_guest(folder, "programs" + which, three, std::string(kMachine) + "prefix = \"programs_\"\n",
              "[[section]]\nname = \"main\"\nchanging_literals = [ " + number(patched) + " ]\nignored = [ { address = " + number(patched) + ", size = 4 } ]\n\n[[copy]]\nname = \"copied\"\nfrom = " + number(stub) + "\nto = " +
                  number(ram_of(p) + kStub) + "\nsize = 12\n");

        save_guest(folder, "holes" + which, holes(p, "holes" + which), std::string(kMachine) + "prefix = \"holes_\"\nallow_unresolved = true\n");
    }

    Assembler bad(0x4000, Profile::sh2);
    bad.function("bad");
    bad.mov(1, r0); bad.half(0);
    save_guest(folder, "bad_code", bad.program("bad_code"), "");
    Assembler slot(0x4000, Profile::sh4);                          // the SH-4 refuses a literal in a delay slot
    slot.function("slot");
    slot.rts(); slot.op(Op::mov_l_pc, r0, 0, 0); slot.word(1);
    save_guest(folder, "bad_slot", slot.program("bad_slot"), "");
    std::FILE* f = std::fopen((folder + "/missing_file.toml").c_str(), "wb");
    if (!f) return 1;
    std::fputs("[main]\nprogram = \"nobody_made_this.nshp\"\noutput = \"generated\"\nname = \"missing_file\"\n", f);
    std::fclose(f);
    return failed ? 1 : 0;
}
