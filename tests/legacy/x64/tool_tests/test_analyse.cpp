// The analysis of the recompiler (src/legacy/x64/analyse) on code that this file assembles: which functions there are, what belongs to each, the tables of its
// switches, the calls that never come back. Everything is compared exactly: a function too many is as wrong as one that is missing.
#include "analyse/program.h"
#include "support/assembler.hpp"

#include "nue_test.h"

#include <algorithm>
#include <chrono>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

using namespace nue::x64recomp;
using namespace nue::x64test;

namespace {

const Operand eax = gpr(32, 0), ecx = gpr(32, 1), edi = gpr(32, 7), esi = gpr(32, 6), rax = gpr(64, 0), rcx = gpr(64, 1), rdx = gpr(64, 2), rdi = gpr(64, 7);
constexpr int32_t kLater = 0x11223344;               // a displacement that Guest::op_place fills in

// Code, and what an image says of it.
class Guest : public Assembler {
public:
    Program p;
    bool good = false;

    Label hidden() { align(16); return here(); }                                                    // a function that nothing names
    Label named() { const Label l = hidden(); named_.push_back(l); return l; }                      // one that the configuration names
    void name(Label l) { named_.push_back(l); }
    void extent(Label begin, Label end, Label parent = kNoLabel) { extents_.push_back({begin, end, parent}); }        // an entry of the unwind data
    void data() { align(16, 0); data_ = bytes.size(); }                                             // no code from here on
    void imported(Label slot, const char* name) { bind(slot); imports_.push_back({slot, name}); value<uint64_t>(0); }
    void offset(Label to) { fixes_.push_back({bytes.size(), to, 4}); value<uint32_t>(0); }          // where `to` is in the image
    void pointer(Label to) { fixes_.push_back({bytes.size(), to, 8}); value<uint64_t>(0); }         // its address; a relocatable image has it in its list only
    // An instruction with the displacement kLater: it becomes where `to` is, as the instruction sees it.
    void op_place(ZydisMnemonic mnemonic, std::initializer_list<Operand> operands, Label to) {
        const size_t begin = bytes.size();
        op(mnemonic, operands);
        for (size_t i = begin; i + 4 <= bytes.size(); ++i)
            if (std::memcmp(bytes.data() + i, &kLater, 4) == 0) { fixes_.push_back({i, to, 4}); return; }
        CHECK(!"the instruction has no such displacement");
    }

    Program& run() {
        finish();
        Image& image = p.image;
        const uint64_t base = image.relocatable ? 0 : image.preferred_base;
        for (const Fix& f : fixes_) {
            const uint64_t to = place(f.label) + base;
            if (f.bytes == 8 && image.relocatable) image.pointers.push_back({f.where, to});
            else std::memcpy(bytes.data() + f.where, &to, f.bytes);                                 // the low bytes first, as on the consoles
        }
        image.name = "t";
        image.memory = bytes;
        const size_t code = data_ ? data_ : bytes.size();
        image.sections.push_back({".text", 0, code, true, false, true});
        if (data_) image.sections.push_back({".rodata", code, bytes.size() - code, true, false, false});
        for (const auto& [slot, name] : imports_) image.imports.push_back({place(slot), "lib", "lib", name, true});
        for (const Entry& e : extents_) {
            const bool fragment = e.parent != kNoLabel;
            image.unwind.push_back({{place(e.begin), place(e.end)}, kNone, fragment, fragment ? place(e.parent) : kNone});
        }
        const auto earlier = [](const UnwindFunction& a, const UnwindFunction& b) { return a.extent.begin < b.extent.begin; };
        std::sort(image.unwind.begin(), image.unwind.end(), earlier);
        for (const Label l : named_) p.config.functions.push_back({place(l), 0});
        good = analyse(p);
        for (const std::string& text : p.problems) std::printf("    problem: %s\n", text.c_str());
        return p;
    }

    const Function& function(Label l) {
        static const Function none{};
        const Function* f = p.function_at(place(l));
        CHECK(f != nullptr);
        return f ? *f : none;
    }

private:
    struct Fix { size_t where; Label label; size_t bytes; };
    struct Entry { Label begin, end, parent; };
    std::vector<Label> named_;
    std::vector<Entry> extents_;
    std::vector<std::pair<Label, const char*>> imports_;
    std::vector<Fix> fixes_;
    size_t data_ = 0;
};

void check_list(const char* what, std::vector<uint64_t> is, std::vector<uint64_t> wanted) {
    std::sort(wanted.begin(), wanted.end());
    const bool same = is == wanted;
    CHECK(same);
    if (same) return;
    std::printf("    %s:", what);
    for (const uint64_t v : is) std::printf(" %llx", static_cast<unsigned long long>(v));
    std::printf("\n    wanted:");
    for (const uint64_t v : wanted) std::printf(" %llx", static_cast<unsigned long long>(v));
    std::printf("\n");
}

void check_functions(Guest& g, std::initializer_list<Label> wanted) {
    std::vector<uint64_t> is, places;
    for (const auto& [rva, f] : g.p.functions) is.push_back(rva);
    for (const Label l : wanted) places.push_back(g.place(l));
    check_list("functions", is, places);
}

// The function is one piece from its start to `end`, each byte in one instruction.
void check_piece(Guest& g, Label begin, Label end) {
    const Function& f = g.function(begin);
    uint64_t at = g.place(begin);
    for (const Step& s : f.steps) { CHECK_EQ(s.rva, at); at = s.next(); }
    CHECK_EQ(at, uint64_t(g.place(end)));
}

// ---- switches

struct Cases {
    Label table = kNoLabel, other = kNoLabel, end = kNoLabel;
    std::vector<Label> at;
    size_t jump = 0;
};

Cases cases_of(Guest& g, unsigned count) {
    Cases c;
    c.table = g.label();
    c.other = g.label();
    for (unsigned i = 0; i < count; ++i) c.at.push_back(g.label());
    return c;
}

void bodies(Guest& g, Cases& c) {
    for (size_t i = 0; i < c.at.size(); ++i) { g.bind(c.at[i]); g.op(ZYDIS_MNEMONIC_MOV, {eax, imm(int64_t(10 * i + 7))}); g.ret(); }
    g.bind(c.other);
    g.op(ZYDIS_MNEMONIC_OR, {eax, imm(-1)});
    g.ret();
    c.end = g.here();
}

void check_table(Guest& g, Label function, const Cases& c, JumpTable::Kind kind, bool bounded, size_t entries) {
    const Function& f = g.function(function);
    CHECK_EQ(f.tables.size(), size_t(1));
    if (f.tables.size() != 1) return;
    const JumpTable& t = f.tables[0];
    CHECK_EQ(t.jump, uint64_t(c.jump));
    CHECK_EQ(t.table, uint64_t(g.place(c.table)));
    CHECK_EQ(int(t.kind), int(kind));
    CHECK_EQ(t.bounded, bounded);
    CHECK_EQ(t.targets.size(), entries);
    for (size_t i = 0; i < std::min(t.targets.size(), c.at.size()); ++i) CHECK_EQ(t.targets[i], uint64_t(g.place(c.at[i])));
    const Step* jump = f.at(c.jump);
    CHECK(jump && jump->flow == Flow::Switch);
    for (const Label l : c.at) CHECK(f.at(g.place(l)) && std::binary_search(f.labels.begin(), f.labels.end(), uint64_t(g.place(l))));
}

// The code from the index on, as clang writes it: entries of 32 bits relative to the table.
void through(Guest& g, Cases& c, unsigned index) {
    g.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, c.table)});
    g.op(ZYDIS_MNEMONIC_MOVSXD, {rcx, mem(4, ZYDIS_REGISTER_RDX, 0, gpr_register(64, index), 4)});
    g.op(ZYDIS_MNEMONIC_ADD, {rcx, rdx});
    c.jump = g.bytes.size();
    g.op(ZYDIS_MNEMONIC_JMP, {rcx});
}

void compare(Guest& g, const Operand& a, int64_t with, Condition leave, Label to) { g.op(ZYDIS_MNEMONIC_CMP, {a, imm(with)}); g.jump_if(leave, to); }
void move(Guest& g, const Operand& to, const Operand& from) { g.op(ZYDIS_MNEMONIC_MOV, {to, from}); }

struct Form { const char* name; void (*write)(Guest&, Cases&); };

// A value of edi from 0 to 3 picks the case; every form makes sure of that in its own way.
const Form kForms[] = {
    {"ja", [](Guest& g, Cases& c) { compare(g, edi, 3, kAbove, c.other); move(g, eax, edi); through(g, c, 0); }},
    {"jae", [](Guest& g, Cases& c) { compare(g, edi, 4, kNotBelow, c.other); move(g, eax, edi); through(g, c, 0); }},
    {"jb to the switch", [](Guest& g, Cases& c) {
        const Label in = g.label();
        compare(g, edi, 4, kBelow, in); g.jump(c.other); g.bind(in); move(g, eax, edi); through(g, c, 0); }},
    {"jbe to the switch", [](Guest& g, Cases& c) {
        const Label in = g.label();
        compare(g, edi, 3, kBelowEqual, in); g.jump(c.other); g.bind(in); move(g, eax, edi); through(g, c, 0); }},
    {"64 bits", [](Guest& g, Cases& c) { compare(g, rdi, 3, kAbove, c.other); through(g, c, 7); }},
    {"a byte", [](Guest& g, Cases& c) { g.op(ZYDIS_MNEMONIC_MOVZX, {eax, gpr(8, 7)}); compare(g, gpr(8, 0), 3, kAbove, c.other); through(g, c, 0); }},
    {"a mask", [](Guest& g, Cases& c) { move(g, eax, edi); g.op(ZYDIS_MNEMONIC_AND, {eax, imm(3)}); through(g, c, 0); }},
    {"a shift", [](Guest& g, Cases& c) { move(g, eax, edi); g.op(ZYDIS_MNEMONIC_SHR, {eax, imm(30)}); through(g, c, 0); }},
    {"a field", [](Guest& g, Cases& c) { move(g, ecx, imm(0x0205)); g.op(ZYDIS_MNEMONIC_BEXTR, {eax, edi, ecx}); through(g, c, 0); }},
    {"none of the upper bits", [](Guest& g, Cases& c) {
        g.raw({0xF7, 0xC7, 0xFC, 0xFF, 0xFF, 0xFF}); g.jump_if(kNotZero, c.other); move(g, eax, edi); through(g, c, 0); }},          // test edi, ~3
    {"a clamp", [](Guest& g, Cases& c) {
        move(g, eax, imm(3)); g.op(ZYDIS_MNEMONIC_CMP, {edi, imm(3)}); g.op(ZYDIS_MNEMONIC_CMOVB, {eax, edi}); through(g, c, 0); }},
    {"the check after the copy", [](Guest& g, Cases& c) { g.op(ZYDIS_MNEMONIC_MOVSXD, {rax, edi}); compare(g, edi, 3, kAbove, c.other); through(g, c, 0); }},
    {"the copy between compare and jump", [](Guest& g, Cases& c) {
        g.op(ZYDIS_MNEMONIC_CMP, {edi, imm(3)}); move(g, eax, edi); g.jump_if(kAbove, c.other); through(g, c, 0); }},
    {"on the stack", [](Guest& g, Cases& c) {
        const Operand slot = mem(4, ZYDIS_REGISTER_RSP, -8);
        move(g, slot, edi); compare(g, slot, 3, kAbove, c.other); move(g, eax, slot); through(g, c, 0); }},
    {"a number in a register", [](Guest& g, Cases& c) {
        move(g, ecx, imm(3)); g.op(ZYDIS_MNEMONIC_CMP, {edi, ecx}); g.jump_if(kAbove, c.other); move(g, eax, edi); through(g, c, 0); }},
    {"moved down", [](Guest& g, Cases& c) {
        g.op(ZYDIS_MNEMONIC_LEA, {eax, mem(8, ZYDIS_REGISTER_RDI, -10)}); compare(g, eax, 3, kAbove, c.other); through(g, c, 0); }},
    {"moved down in place", [](Guest& g, Cases& c) {
        g.op(ZYDIS_MNEMONIC_SUB, {edi, imm(10)}); compare(g, edi, 3, kAbove, c.other); move(g, eax, edi); through(g, c, 0); }},
    {"two ways with a check each", [](Guest& g, Cases& c) {
        const Label second = g.label(), both = g.label();
        g.op(ZYDIS_MNEMONIC_TEST, {esi, esi}); g.jump_if(kZero, second);
        compare(g, edi, 1, kAbove, c.other); move(g, eax, edi); g.jump(both);
        g.bind(second); compare(g, edi, 3, kAbove, c.other); move(g, eax, edi);
        g.bind(both); through(g, c, 0); }},
    {"a number on one way", [](Guest& g, Cases& c) {
        const Label both = g.label();
        move(g, eax, imm(3)); g.op(ZYDIS_MNEMONIC_TEST, {esi, esi}); g.jump_if(kZero, both);
        compare(g, edi, 2, kAbove, c.other); move(g, eax, edi);
        g.bind(both); through(g, c, 0); }},
    {"a smaller check for something else before", [](Guest& g, Cases& c) {
        const Label small = g.label();
        compare(g, edi, 1, kBelowEqual, small); compare(g, edi, 3, kAbove, c.other); move(g, eax, edi); through(g, c, 0);
        g.bind(small); g.ret(); }},
    {"the table's address from before a loop", [](Guest& g, Cases& c) {
        g.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, c.table)});
        const Label top = g.here();
        g.op(ZYDIS_MNEMONIC_DEC, {esi}); g.jump_if(kNotZero, top);
        compare(g, edi, 3, kAbove, c.other); move(g, eax, edi);
        g.op(ZYDIS_MNEMONIC_MOVSXD, {rax, mem(4, ZYDIS_REGISTER_RDX, 0, ZYDIS_REGISTER_RAX, 4)}); g.op(ZYDIS_MNEMONIC_ADD, {rax, rdx});
        c.jump = g.bytes.size(); g.op(ZYDIS_MNEMONIC_JMP, {rax}); }},
    {"cdqe, and the sum by lea", [](Guest& g, Cases& c) {
        compare(g, edi, 3, kAbove, c.other); move(g, eax, edi);
        g.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, c.table)}); move(g, eax, mem(4, ZYDIS_REGISTER_RDX, 0, ZYDIS_REGISTER_RAX, 4)); g.op(ZYDIS_MNEMONIC_CDQE);
        g.op(ZYDIS_MNEMONIC_LEA, {rcx, mem(8, ZYDIS_REGISTER_RAX, 0, ZYDIS_REGISTER_RDX, 1)});
        c.jump = g.bytes.size(); g.op(ZYDIS_MNEMONIC_JMP, {rcx}); }},
    {"other work in between, and a jump", [](Guest& g, Cases& c) {
        const Label rest = g.label();
        compare(g, edi, 3, kAbove, c.other); move(g, eax, edi); g.op(ZYDIS_MNEMONIC_INC, {esi});
        g.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, c.table)}); move(g, gpr(64, 8), rdx);
        g.op(ZYDIS_MNEMONIC_MOVSXD, {rcx, mem(4, ZYDIS_REGISTER_RDX, 0, ZYDIS_REGISTER_RAX, 4)}); g.op(ZYDIS_MNEMONIC_DEC, {esi}); g.jump(rest);
        g.bind(rest); g.op(ZYDIS_MNEMONIC_ADD, {rcx, gpr(64, 8)});
        c.jump = g.bytes.size(); g.op(ZYDIS_MNEMONIC_JMP, {rcx}); }},
};

TEST_CASE(checked_switches) {
    Guest g;
    std::vector<Label> functions;
    std::vector<Cases> all;
    for (const Form& form : kForms) {
        functions.push_back(g.named());
        Cases c = cases_of(g, 4);
        form.write(g, c);
        bodies(g, c);
        g.align(4);
        g.bind(c.table);
        for (const Label l : c.at) g.relative_to(l, c.table);
        g.relative_to(c.other, c.table);                                   // it would do as a fifth entry: only the check says that it is none
        all.push_back(c);
    }
    const Program& p = g.run();
    CHECK(g.good);
    CHECK_EQ(p.functions.size(), functions.size());
    CHECK_EQ(p.data_in_code.size(), functions.size());
    for (size_t i = 0; i < functions.size(); ++i) {
        const int before = nue_test::failures();
        check_table(g, functions[i], all[i], JumpTable::Relative32, true, 4);
        check_piece(g, functions[i], g.function(functions[i]).at(g.place(all[i].other)) ? all[i].end : all[i].other);        // where nobody goes is no code
        if (i < p.data_in_code.size()) CHECK(p.data_in_code[i].begin == g.place(all[i].table) && p.data_in_code[i].end == g.place(all[i].table) + 16);
        if (nue_test::failures() != before) std::printf("    in the switch \"%s\"\n", kForms[i].name);
    }

    // What was found, as a configuration, gives the same again without a look at the checks.
    std::string error;
    CHECK(write_analysis(p, "nue_x64_analysis.toml", error));
    Program again;
    CHECK(read_config_file("nue_x64_analysis.toml", again.config, error));
    std::remove("nue_x64_analysis.toml");
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(again.config.jump_tables.size(), functions.size());
    again.image = p.image;
    CHECK(analyse(again));
    CHECK_EQ(again.functions.size(), p.functions.size());
    for (const auto& [rva, f] : p.functions) {
        const Function* other = again.function_at(rva);
        CHECK(other && other->tables.size() == 1 && other->tables[0].targets == f.tables[0].targets);
        CHECK(other && other->steps.size() == f.steps.size() && other->labels == f.labels);
    }
}

// The switch of the pipeline test, which gives its table to the recompiler; here without.
TEST_CASE(choose) {
    Guest g;
    const Label f = g.named();
    Cases c = cases_of(g, 4);
    compare(g, edi, 3, kAbove, c.other);
    move(g, ecx, edi);
    through(g, c, 1);
    for (int i = 0; i < 4; ++i) { g.bind(c.at[size_t(i)]); move(g, eax, imm(10 * i + 7)); g.ret(); }
    g.bind(c.other);
    move(g, rax, imm(-1));
    g.ret();
    g.align(4);
    g.bind(c.table);
    for (const Label l : c.at) g.relative_to(l, c.table);
    const Program& p = g.run();
    CHECK(g.good);
    check_functions(g, {f});
    check_table(g, f, c, JumpTable::Relative32, true, 4);
    CHECK_EQ(p.data_in_code.size(), size_t(1));
    check_list("labels", g.function(f).labels, {g.place(c.at[0]), g.place(c.at[1]), g.place(c.at[2]), g.place(c.at[3]), g.place(c.other)});
}

TEST_CASE(tables_of_addresses) {
    for (const bool relocatable : {false, true}) {
        Guest g;
        g.p.image.relocatable = relocatable;
        g.p.image.preferred_base = 0x400000;
        std::vector<Label> functions;
        std::vector<Cases> all;
        for (int form = relocatable ? 1 : 0; form < 3; ++form) {
            functions.push_back(g.named());
            Cases c = cases_of(g, 3);
            compare(g, edi, 2, kAbove, c.other);
            move(g, edi, edi);
            if (form == 0) {                                               // the address in the instruction itself
                c.jump = g.bytes.size();
                g.op_place(ZYDIS_MNEMONIC_JMP, {mem(8, ZYDIS_REGISTER_NONE, kLater, ZYDIS_REGISTER_RDI, 8)}, c.table);
            } else {
                g.op(ZYDIS_MNEMONIC_LEA, {rax, at(8, c.table)});
                const Operand entry = mem(8, ZYDIS_REGISTER_RAX, 0, ZYDIS_REGISTER_RDI, 8);
                if (form == 2) move(g, rax, entry);
                c.jump = g.bytes.size();
                g.op(ZYDIS_MNEMONIC_JMP, {form == 2 ? rax : entry});
            }
            bodies(g, c);
            all.push_back(c);
        }
        g.data();
        for (const Cases& c : all) { g.bind(c.table); for (const Label l : c.at) g.pointer(l); g.pointer(c.other); }
        const Program& p = g.run();
        CHECK(g.good);
        CHECK_EQ(p.functions.size(), functions.size());                    // the addresses in the tables are places in functions, not functions
        CHECK(p.data_in_code.empty());
        for (size_t i = 0; i < functions.size(); ++i) check_table(g, functions[i], all[i], JumpTable::Absolute64, true, 3);
    }
}

// Microsoft's compiler: entries relative to the image, the table behind the code and inside the extent of the function, a table of bytes in front of it.
TEST_CASE(tables_of_offsets_in_the_image) {
    Guest g;
    g.p.image.format = ImageFormat::Pe;
    g.p.image.abi = Abi::Win64;
    const Label image = g.here();
    for (int i = 0; i < 16; ++i) g.byte(0);
    const uint8_t picks[] = {0, 1, 2, 2, 1, 0, 1, 2, 0, 1};
    Label functions[3], ends[3], bytes_at = g.label();
    std::vector<Cases> all;
    for (int form = 0; form < 3; ++form) {
        functions[form] = g.hidden();
        Cases c = cases_of(g, 3);
        g.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, image)});
        if (form != 2) compare(g, ecx, form == 0 ? 2 : 9, kAbove, c.other);                          // the third leaves the check away: __assume(0)
        g.op(ZYDIS_MNEMONIC_MOVSXD, {rax, ecx});
        if (form == 1) g.op_place(ZYDIS_MNEMONIC_MOVZX, {eax, mem(1, ZYDIS_REGISTER_RDX, kLater, ZYDIS_REGISTER_RAX, 1)}, bytes_at);
        g.op_place(ZYDIS_MNEMONIC_MOV, {ecx, mem(4, ZYDIS_REGISTER_RDX, kLater, ZYDIS_REGISTER_RAX, 4)}, c.table);
        g.op(ZYDIS_MNEMONIC_ADD, {rcx, rdx});
        c.jump = g.bytes.size();
        g.op(ZYDIS_MNEMONIC_JMP, {rcx});
        bodies(g, c);
        g.align(4);
        g.bind(c.table);
        for (const Label l : c.at) g.offset(l);
        if (form == 1) { g.bind(bytes_at); for (const uint8_t b : picks) g.byte(b); }
        ends[form] = g.here();
        if (form == 2) g.offset(all[0].at[0]);                             // code of another function: here the table without a check ends
        g.extent(functions[form], ends[form]);
        all.push_back(c);
    }
    const Program& p = g.run();
    CHECK(g.good);
    check_functions(g, {functions[0], functions[1], functions[2]});
    for (int form = 0; form < 3; ++form) check_table(g, functions[form], all[size_t(form)], JumpTable::ImageRelative32, form != 2, 3);
    CHECK_EQ(g.function(functions[1]).tables.at(0).index_table, uint64_t(g.place(bytes_at)));
    CHECK_EQ(g.function(functions[0]).tables.at(0).index_table, kNone);
    CHECK(p.is_data(g.place(bytes_at) + 9) && !p.is_data(g.place(bytes_at) + 10));
}

TEST_CASE(tables_and_code_side_by_side) {
    Guest g;
    // No check at all, and the first case right behind the table: that is where the table ends.
    const Label open = g.named();
    Cases first = cases_of(g, 3);
    move(g, eax, mem(4, ZYDIS_REGISTER_RSI));
    through(g, first, 0);
    g.bind(first.table);
    for (const Label l : first.at) g.relative_to(l, first.table);
    bodies(g, first);
    // The table behind a call that does not come back: it is read as code before anybody knows that it is a table.
    const Label closed = g.named(), fatal = g.label(), call = g.label();
    Cases second = cases_of(g, 4);
    compare(g, edi, 3, kAbove, second.other);
    move(g, eax, edi);
    through(g, second, 0);
    const Label dead = second.other;
    second.other = g.label();
    g.bind(dead);
    g.bind(call);
    g.call(fatal);
    g.bind(second.table);
    for (const Label l : second.at) g.relative_to(l, second.table);
    const size_t behind = g.bytes.size();
    bodies(g, second);
    g.align(16);
    g.bind(fatal);
    g.op(ZYDIS_MNEMONIC_UD2);

    const Program& p = g.run();
    CHECK(g.good);
    check_functions(g, {open, closed, fatal});
    check_table(g, open, first, JumpTable::Relative32, false, 3);
    check_table(g, closed, second, JumpTable::Relative32, true, 4);
    const Function& f = g.function(closed);
    const Step* s = f.at(g.place(call));
    CHECK(s && s->flow == Flow::Call && !s->returns);
    for (const Step& step : f.steps) CHECK(step.next() <= g.place(second.table) || step.rva >= behind);
    CHECK_EQ(p.data_in_code.size(), size_t(2));
}

// A byte picks one of 256 handlers and nothing checks it; the entries end where they stop being places in the code.
TEST_CASE(a_byte_and_no_check) {
    Guest g;
    const Label f = g.named();
    Cases c = cases_of(g, 5);
    g.op(ZYDIS_MNEMONIC_MOVZX, {eax, mem(1, ZYDIS_REGISTER_RSI, 0, ZYDIS_REGISTER_RDI, 1)});
    through(g, c, 0);
    bodies(g, c);
    g.align(4);
    g.bind(c.table);
    for (const Label l : c.at) g.relative_to(l, c.table);
    g.value<uint32_t>(0x7FFFFFFF);
    // and one that adds to an entry of which nobody knows the table: it is reported
    const Label unknown = g.named();
    g.op(ZYDIS_MNEMONIC_MOVSXD, {rcx, mem(4, ZYDIS_REGISTER_RDX, 0, ZYDIS_REGISTER_RAX, 4)});
    g.op(ZYDIS_MNEMONIC_ADD, {rcx, rdx});
    g.op(ZYDIS_MNEMONIC_JMP, {rcx});
    g.run();
    check_table(g, f, c, JumpTable::Relative32, false, 5);
    CHECK(!g.good);
    CHECK_EQ(g.p.problems.size(), size_t(1));
    CHECK_EQ(g.function(unknown).tables.size(), size_t(0));
    CHECK(g.p.problems.at(0).find("jump_tables") != std::string::npos);
}

// Cases that are functions of their own: the jump to them is a tail call, and what nobody had named is a function from then on.
TEST_CASE(cases_in_other_functions) {
    Guest g;
    const Label f = g.named(), known = g.label(), unknown = g.label();
    Cases c = cases_of(g, 2);
    compare(g, edi, 3, kAbove, c.other);
    move(g, eax, edi);
    through(g, c, 0);
    bodies(g, c);
    g.bind(c.table);
    for (const Label l : {c.at[0], known, c.at[1], unknown}) g.relative_to(l, c.table);
    g.align(16);
    g.bind(known);
    g.name(known);
    g.ret();
    g.align(16);
    g.bind(unknown);
    g.op(ZYDIS_MNEMONIC_INC, {eax});
    g.ret();
    g.run();
    CHECK(g.good);
    check_functions(g, {f, known, unknown});
    check_piece(g, f, c.end);
    CHECK_EQ(g.function(f).tables.size(), size_t(1));
    if (g.function(f).tables.size() != 1) return;
    const JumpTable& t = g.function(f).tables[0];
    CHECK(t.bounded && t.targets == std::vector<uint64_t>({g.place(c.at[0]), g.place(known), g.place(c.at[1]), g.place(unknown)}));
    check_list("labels", g.function(f).labels, {g.place(c.at[0]), g.place(c.at[1]), g.place(c.other)});
    CHECK(g.function(unknown).origin == Origin::Code);
}

// ---- what comes back

// A function with the bytes of another one inside an instruction: mov eax, imm32; ret. Inside the number: xor eax, eax; ret.
Label with_a_false_start(Guest& g, Label& inside) {
    const Label f = g.named();
    g.byte(0xB8);
    inside = g.here();
    g.raw({0x31, 0xC0, 0xC3, 0x90});
    g.ret();
    return f;
}

TEST_CASE(calls_that_never_come_back) {
    Guest g;
    Label inside;
    const Label victim = with_a_false_start(g, inside);
    const Label fatal = g.label(), one = g.named();
    g.op(ZYDIS_MNEMONIC_SUB, {gpr(64, 4), imm(8)});
    g.call(fatal);
    const Label one_end = g.here();
    g.call(inside);                                                        // never reached: it names a start that is none
    const Label two = g.named(), left = g.label();                         // two calls, no way out
    g.op(ZYDIS_MNEMONIC_TEST, {edi, edi});
    g.jump_if(kZero, left);
    g.call(one);
    g.bind(left);
    g.call(one);
    const Label two_end = g.here();
    g.raw({0x06, 0x06});
    const Label three = g.named();                                         // ends in it by a jump
    g.jump(two);
    const Label four = g.named(), out = g.label(), last = g.label();       // comes back on one of its ways
    g.op(ZYDIS_MNEMONIC_TEST, {edi, edi});
    g.jump_if(kZero, out);
    g.bind(last);
    g.call(three);
    g.call(inside);
    g.raw({0x06, 0x06});
    g.bind(out);
    g.ret();
    const Label loop = g.named();                                          // never ends, and is not said to: nobody can tell what it waits for
    g.jump(loop);
    const Label indirect = g.named();
    g.op(ZYDIS_MNEMONIC_JMP, {rax});
    g.align(16);
    g.bind(fatal);
    g.op(ZYDIS_MNEMONIC_UD2);

    g.run();
    CHECK(g.good);
    check_functions(g, {victim, one, two, three, four, loop, indirect, fatal});
    for (const Label l : {fatal, one, two, three}) CHECK(g.function(l).no_return);
    for (const Label l : {victim, four, loop, indirect}) CHECK(!g.function(l).no_return);
    check_piece(g, one, one_end);
    check_piece(g, two, two_end);
    const Step* s = g.function(four).at(g.place(last));
    CHECK(s && !s->returns);
    CHECK_EQ(g.function(four).steps.size(), size_t(4));
    CHECK_EQ(g.p.notes.size(), size_t(1));                                 // the start inside the instruction is gone, and said so
}

TEST_CASE(imports) {
    Guest g;
    const Label stop = g.label(), again = g.label(), other = g.label(), thunk = g.label();
    const Label direct = g.named();
    g.op(ZYDIS_MNEMONIC_CALL, {at(8, stop)});
    const Label direct_end = g.here();
    g.raw({0x06, 0x06});
    const Label indirect = g.named();                                      // through a function that only jumps to the import
    g.call(thunk);
    const Label indirect_end = g.here();
    g.raw({0x06, 0x06});
    const Label saves = g.named();
    g.op(ZYDIS_MNEMONIC_CALL, {at(8, again)});
    const Label back = g.here();
    g.op(ZYDIS_MNEMONIC_CALL, {at(8, other)});
    g.op(ZYDIS_MNEMONIC_JMP, {at(8, other)});
    const Label saves_end = g.here();
    g.align(16);
    g.bind(thunk);
    g.op(ZYDIS_MNEMONIC_JMP, {at(8, stop)});
    g.data();
    g.imported(stop, "abort");
    g.imported(again, "setjmp");
    g.imported(other, "puts");
    g.run();
    CHECK(g.good);
    check_functions(g, {direct, indirect, saves, thunk});
    for (const Label l : {direct, indirect, thunk}) CHECK(g.function(l).no_return);
    check_piece(g, direct, direct_end);
    check_piece(g, indirect, indirect_end);
    check_piece(g, saves, saves_end);
    const Function& f = g.function(saves);
    CHECK(!f.no_return);
    check_list("resume points", f.resume, {g.place(back)});                // longjmp comes back there
    check_list("labels", f.labels, {g.place(back)});
    CHECK(f.steps.back().flow == Flow::TailIndirect && f.steps.back().import && f.steps.back().import->name == "puts");
}

// ---- what belongs to a function

TEST_CASE(two_streams_of_instructions) {
    Guest g;
    Label inside = g.label();
    const Label f = g.named();
    g.op(ZYDIS_MNEMONIC_TEST, {edi, edi});
    g.jump_if(kZero, inside);
    g.byte(0xB8);                                                          // mov eax, imm32, or from its second byte: xor eax, eax; ret
    g.bind(inside);
    g.raw({0x31, 0xC0, 0xC3, 0x90});
    g.ret();
    g.run();
    CHECK(g.good);
    check_functions(g, {f});
    const uint64_t at = g.place(inside);
    std::vector<uint64_t> steps;
    for (const Step& s : g.function(f).steps) steps.push_back(s.rva);
    check_list("steps", steps, {g.place(f), g.place(f) + 2, at - 1, at, at + 2, at + 4});
    // mov eax goes on behind the other stream; its next instruction in memory is not the one that runs next, and has a label
    check_list("labels", g.function(f).labels, {at, at + 4});
}

TEST_CASE(one_function_runs_into_the_next) {
    Guest g;
    const Label first = g.named();
    g.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    const Label second = g.here(), top = g.here();
    g.name(second);
    g.op(ZYDIS_MNEMONIC_INC, {eax});
    g.op(ZYDIS_MNEMONIC_CMP, {eax, edi});
    g.jump_if(kNotZero, top);
    g.jump_if(kZero, first);
    const Label end = g.here();
    g.ret();
    g.run();
    CHECK(g.good);
    check_functions(g, {first, second});
    check_piece(g, first, second);
    CHECK(g.function(first).labels.empty());
    CHECK_EQ(g.function(second).steps.back().rva, uint64_t(g.place(end)));
    const Step& leaves = g.function(second).steps.at(3);
    CHECK(leaves.flow == Flow::Branch && leaves.leaves && leaves.target == g.place(first));
    CHECK(!g.function(second).steps.at(2).leaves);
}

// A jump over filler goes to the next function, also when nobody named that one; a call into the middle of what had been read as one function makes two.
TEST_CASE(starts_that_turn_up) {
    Guest g;
    const Label caller = g.named(), middle = g.label(), jumped = g.label();
    g.call(middle);
    g.jump(jumped);
    const Label caller_end = g.here();
    g.align(16);
    g.bind(jumped);
    g.ret();
    const Label jumped_end = g.here();
    const Label whole = g.named();
    g.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    g.bind(middle);
    g.op(ZYDIS_MNEMONIC_INC, {eax});
    g.ret();
    const Label whole_end = g.here();
    g.run();
    CHECK(g.good);
    check_functions(g, {caller, whole, middle, jumped});
    check_piece(g, caller, caller_end);
    check_piece(g, whole, middle);
    check_piece(g, middle, whole_end);
    check_piece(g, jumped, jumped_end);
    CHECK(g.function(caller).steps.back().flow == Flow::TailCall);
    CHECK(g.function(jumped).origin == Origin::Code && g.function(whole).origin == Origin::Image);
}

TEST_CASE(functions_in_pieces) {
    for (const bool declared : {true, false}) {                            // the cold block is a fragment of the function, or stands for itself
        Guest g;
        g.p.image.format = ImageFormat::Pe;
        const Label f = g.hidden(), cold = g.label(), back = g.label();
        g.op(ZYDIS_MNEMONIC_TEST, {edi, edi});
        g.jump_if(kZero, cold);
        g.bind(back);
        g.ret();
        const Label f_end = g.here();
        const Label other = g.hidden();
        g.ret();
        const Label other_end = g.here();
        g.align(16);
        g.bind(cold);
        g.op(ZYDIS_MNEMONIC_INC, {eax});
        g.jump(back);
        const Label cold_end = g.here();
        g.extent(f, f_end);
        g.extent(other, other_end);
        g.extent(cold, cold_end, declared ? f : kNoLabel);
        g.run();
        CHECK(g.good);
        const Function& whole = g.function(f);
        if (declared) {
            check_functions(g, {f, other});
            CHECK_EQ(whole.parts.size(), size_t(2));
            CHECK_EQ(whole.steps.size(), size_t(5));
            check_list("labels", whole.labels, {g.place(back), g.place(cold)});
            CHECK(!whole.steps.at(1).leaves);
        } else {                                                           // `back` is entered from another function, so it is one
            check_functions(g, {f, other, cold, back});
            CHECK_EQ(whole.steps.size(), size_t(2));
            CHECK(whole.steps.at(1).leaves);
            CHECK(g.function(cold).steps.back().flow == Flow::TailCall);
        }
    }
}

// ---- starts that nothing states

TEST_CASE(guesses) {
    Guest g;
    g.p.image.format = ImageFormat::Pe;
    const Label pointed = g.label(), leaf = g.label(), given = g.label(), inside = g.label(), thunk = g.label();
    const Label slot = g.label(), text = g.label(), no_code = g.label();
    const Label f = g.hidden();
    g.op(ZYDIS_MNEMONIC_LEA, {rcx, at(8, given)});
    g.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, inside)});                        // an address in this very function
    g.bind(inside);
    g.ret();
    const Label f_end = g.here();
    g.align(16);
    g.bind(leaf);                                                          // only its place speaks for it
    g.op(ZYDIS_MNEMONIC_LEA, {eax, mem(8, ZYDIS_REGISTER_RCX, 1)});
    g.ret();
    g.bind(thunk);                                                         // the same, and directly behind it
    g.op(ZYDIS_MNEMONIC_JMP, {at(8, slot)});
    g.align(16);
    g.bind(given);
    g.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    g.ret();
    g.align(16);
    g.bind(pointed);
    g.op(ZYDIS_MNEMONIC_SUB, {gpr(64, 4), imm(40)});
    g.op(ZYDIS_MNEMONIC_CALL, {rcx});
    g.op(ZYDIS_MNEMONIC_ADD, {gpr(64, 4), imm(40)});
    g.ret();
    g.align(16);
    g.bind(no_code);                                                       // decodes at first and then not
    g.raw({0x48, 0x8B, 0x01, 0x06, 0x06});
    g.align(16);
    g.bind(text);
    for (const char* c = "a string"; *c; ++c) g.byte(uint8_t(*c));
    g.align(16, 0);
    const Label last = g.hidden();
    g.ret();
    const Label last_end = g.here();
    g.extent(f, f_end);
    g.extent(last, last_end);
    g.data();
    g.imported(slot, "Anything");
    const Label data = g.here();
    for (const Label l : {pointed, no_code, text, inside, data}) g.pointer(l);
    g.run();
    CHECK(g.good);
    check_functions(g, {f, leaf, thunk, given, pointed, last});
    CHECK(g.function(leaf).origin == Origin::Guess && g.function(thunk).origin == Origin::Guess);
    CHECK(g.function(given).origin == Origin::Pointer && g.function(pointed).origin == Origin::Pointer);
}

TEST_CASE(starts_that_are_none) {
    Guest g;
    Label inside;
    const Label victim = with_a_false_start(g, inside);
    Program& p = g.run();
    CHECK(g.good);
    CHECK(add_function(p, g.place(inside), Origin::Pointer) != nullptr);
    build_functions(p);
    CHECK_EQ(p.functions.size(), size_t(2));
    CHECK(prune(p));
    check_functions(g, {victim});
    CHECK_EQ(p.dropped.count(g.place(inside)), size_t(1));
    CHECK_EQ(p.notes.size(), size_t(1));
    CHECK(p.problems.empty());
    CHECK(!prune(p));
    CHECK_EQ(g.function(victim).steps.size(), size_t(2));
}

// What is behind a call runs over the start of a function that the image names: the call does not come back. The function stays.
TEST_CASE(a_start_behind_a_call) {
    Guest g;
    const Label callee = g.named();
    g.ret();
    const Label f = g.named();
    for (int i = 0; i < 10; ++i) g.byte(0x90);
    g.call(callee);
    const Label end = g.here();
    g.byte(0xB8);
    const Label next = g.named();
    g.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    g.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
    g.ret();
    const Label next_end = g.here();
    CHECK_EQ(g.place(next), g.place(end) + 1);
    g.run();
    CHECK(g.good);
    check_functions(g, {callee, f, next});
    check_piece(g, f, end);
    check_piece(g, next, next_end);
    CHECK(!g.function(f).steps.back().returns);
}

// ---- the configuration

TEST_CASE(given_by_hand) {
    Guest g;
    const Label f = g.named();
    Cases c = cases_of(g, 3);
    g.op(ZYDIS_MNEMONIC_LEA, {rdx, at(8, c.table)});
    c.jump = g.bytes.size() + 4 + 3;                                       // behind the next two instructions
    g.op(ZYDIS_MNEMONIC_MOVSXD, {rcx, mem(4, ZYDIS_REGISTER_RDX, 0, ZYDIS_REGISTER_RAX, 4)});
    g.op(ZYDIS_MNEMONIC_ADD, {rcx, rdx});
    CHECK_EQ(g.bytes.size(), c.jump);
    g.op(ZYDIS_MNEMONIC_JMP, {rcx});
    bodies(g, c);
    g.bind(c.table);
    for (const Label l : c.at) g.relative_to(l, c.table);
    g.relative_to(c.other, c.table);
    const Label quiet = g.named();                                         // said to never return, whatever it looks like
    g.ret();
    const Label caller = g.named();
    g.call(quiet);
    const Label caller_end = g.here();
    g.raw({0x06});
    ManualJumpTable t;
    t.jump = c.jump;
    t.table = g.place(c.table);
    t.count = 3;                                                           // one less than what a look at the table gives
    g.p.config.jump_tables.push_back(t);
    g.p.config.no_return.push_back(g.place(quiet));
    g.p.config.host_functions[g.place(caller) + 0x100000] = "nobody";      // there is no code there
    g.run();
    CHECK(!g.good);
    CHECK_EQ(g.p.problems.size(), size_t(1));
    check_functions(g, {f, quiet, caller});
    check_table(g, f, c, JumpTable::Relative32, true, 3);
    check_piece(g, caller, caller_end);
}

// ---- size

// A piece of code of eight functions as a title has them, again and again up to 60 MB. The time is printed, not checked.
TEST_CASE(a_large_image) {
    Guest g;
    constexpr size_t kFunctions = 8;
    Label starts[kFunctions], ends[kFunctions];
    const Label fatal = g.label();
    for (size_t n = 0; n < kFunctions - 1; ++n) {
        starts[n] = g.hidden();
        const Label out = g.label(), top = g.label();
        g.op(ZYDIS_MNEMONIC_PUSH, {gpr(64, 3)});
        move(g, gpr(64, 3), rdi);
        if (n != 0) g.call(starts[n - 1]);
        g.bind(top);
        for (unsigned i = 0; i < 12 * (n + 1); ++i) {
            const Label skip = g.label();
            move(g, eax, mem(4, ZYDIS_REGISTER_RBX, 4 * i));
            g.op(ZYDIS_MNEMONIC_ADD, {eax, esi});
            g.op(ZYDIS_MNEMONIC_CMP, {eax, imm(i + 100)});
            g.jump_if(kGreater, skip);
            move(g, mem(4, ZYDIS_REGISTER_RBX, 4 * i), eax);
            g.bind(skip);
        }
        g.op(ZYDIS_MNEMONIC_DEC, {esi});
        g.jump_if(kNotZero, top);
        if (n % 3 == 1) {
            Cases c = cases_of(g, 6);
            compare(g, eax, 5, kAbove, c.other);
            through(g, c, 0);
            for (const Label l : c.at) { g.bind(l); g.op(ZYDIS_MNEMONIC_INC, {eax}); g.jump(out); }
            g.bind(c.other);
            g.call(fatal);
            g.bind(c.table);
            for (const Label l : c.at) g.relative_to(l, c.table);
        }
        g.bind(out);
        g.op(ZYDIS_MNEMONIC_POP, {gpr(64, 3)});
        g.ret();
        ends[n] = g.here();
    }
    g.align(16);
    g.bind(fatal);
    starts[kFunctions - 1] = fatal;
    g.op(ZYDIS_MNEMONIC_UD2);
    ends[kFunctions - 1] = g.here();
    g.align(16);
    const std::vector<uint8_t> piece = g.finish();

    const auto measure = [&](Program& p, const char* how, size_t copies) {
        const auto before = std::chrono::steady_clock::now();
        CHECK(analyse(p));
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
        size_t steps = 0, tables = 0, silent = 0;
        for (const auto& [rva, f] : p.functions) { steps += f.steps.size(); tables += f.tables.size(); silent += f.no_return; }
        std::printf("    %s: %zu functions, %zu instructions, %zu tables: %.1f s\n", how, p.functions.size(), steps, tables, seconds);
        CHECK_EQ(p.functions.size(), copies * kFunctions);
        CHECK_EQ(steps, copies * 1767);                                    // as many as the loops above have written
        CHECK_EQ(p.data_in_code.size(), tables);
        CHECK_EQ(tables, copies * 2);
        CHECK_EQ(silent, copies);
        CHECK(p.problems.empty());
    };
    const size_t copies = (size_t(60) << 20) / piece.size();
    CHECK(copies > 8000);
    Program p;
    p.image.name = "large";
    p.image.memory.reserve(copies * piece.size());
    for (size_t i = 0; i < copies; ++i) {
        const uint64_t base = p.image.memory.size();
        p.image.memory.insert(p.image.memory.end(), piece.begin(), piece.end());
        for (size_t n = 0; n < kFunctions; ++n)
            p.image.unwind.push_back({{base + g.place(starts[n]), base + g.place(ends[n])}, kNone, false, kNone});
    }
    p.image.sections.push_back({".text", 0, p.image.memory.size(), true, false, true});
    measure(p, "with unwind data", copies);

    // And without, everything listed in the configuration, as in one that a port has frozen. No list may be looked through from its start each time.
    Program listed;
    for (const auto& [rva, f] : p.functions) {
        listed.config.functions.push_back({rva, 0});
        if (f.no_return) listed.config.no_return.push_back(rva);
        for (const JumpTable& t : f.tables) {
            ManualJumpTable m;
            m.jump = t.jump;
            m.table = t.table;
            m.count = static_cast<uint32_t>(t.targets.size());
            listed.config.jump_tables.push_back(m);
        }
    }
    listed.image = std::move(p.image);
    listed.image.unwind.clear();
    p = Program{};
    measure(listed, "with everything listed", copies);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(checked_switches);
    RUN(choose);
    RUN(tables_of_addresses);
    RUN(tables_of_offsets_in_the_image);
    RUN(tables_and_code_side_by_side);
    RUN(a_byte_and_no_check);
    RUN(cases_in_other_functions);
    RUN(calls_that_never_come_back);
    RUN(imports);
    RUN(two_streams_of_instructions);
    RUN(one_function_runs_into_the_next);
    RUN(starts_that_turn_up);
    RUN(functions_in_pieces);
    RUN(guesses);
    RUN(starts_that_are_none);
    RUN(a_start_behind_a_call);
    RUN(given_by_hand);
    RUN(a_large_image);
TEST_MAIN_END
