// One function for every form of a switch, all with the same answer: 100 + n for the numbers that have a case, 0 for the others. Made twice: by guest.cpp for the recompiler,
// by run.cpp to know where they begin.
#pragma once
#include "a64/switches/builder.hpp"

namespace a64_test {

struct Form { std::string name; uint32_t count; uint32_t first = 0; };

struct Forms : Guest {
    std::vector<Form> forms;

    Forms() {
        // The first one stands at a place that options.toml knows: told(const uint8_t** table, n).
        label("told");
        ldr(9, 0);
        ldrb_x(8, 9, 1);
        adr(10, "told 0");
        add_lsl(10, 10, 8, 2);
        br(10);
        for (uint32_t k = 0; k < 4; ++k) { label("told " + std::to_string(k)); movz(0, 100 + k); ret(); }       // the options do not have the last one

        form("bytes", 6, 0, [&](const std::string& f) {
            mov_w(8, 0);
            place_of(9, f + " table");
            adr(10, f + " 0");
            ldrb_x(11, 9, 8);
            add_lsl(10, 10, 11, 2);
            br(10);
            rodata(f + " table", 1, 2, f + " 0", cases(f, 6));
        });
        form("halves", 300, 0, [&](const std::string& f) {                                                       // more than bytes reach
            mov_w(8, 0);
            place_of(9, f + " table");
            adr(10, f + " 0");
            ldrh_x(11, 9, 8);
            add_lsl(10, 10, 11, 2);
            br(10);
            rodata(f + " table", 2, 2, f + " 0", cases(f, 300));
        });
        form("words", 9, 0, [&](const std::string& f) {
            place_of(9, f + " table");
            ldrsw_w(8, 9, 0);
            add_reg(9, 8, 9);
            br(9);
            rodata(f + " table", 4, 0, f + " table", cases(f, 9));
        });
        form("signed bytes", 40, 0, [&](const std::string& f) {                                                  // the base is in the middle
            place_of(1, f + " table");
            ldrb_w(1, 1, 0);
            adr(2, f + " 20");
            add_sxtb2(1, 2, 1);
            br(1);
            rodata(f + " table", 1, 2, f + " 20", cases(f, 40));
        });
        form("signed halves", 7, 0, [&](const std::string& f) {
            place_of(1, f + " table");
            ldrh_w(1, 1, 0);
            adr(2, f + " 6");
            add_sxth2(1, 2, 1);
            br(1);
            rodata(f + " table", 2, 2, f + " 6", cases(f, 7));
        });
        form("in the code", 7, 0, [&](const std::string& f) {
            adr(9, f + " table");
            ldrb_w(8, 9, 0);
            adr(10, f + " br");
            add_lsl(10, 10, 8, 2);
            label(f + " br");
            br(10);
            table_here(f + " table", 1, 2, f + " br", cases(f, 7));
        });
        form("addresses", 5, 0, [&](const std::string& f) {
            mov_w(8, 0);
            place_of(9, f + " table");
            ldr_index(8, 9, 8);
            br(8);
            pointers(f + " table", cases(f, 5));
        });
        form("from ten", 5, 10, [&](const std::string& f) {
            sub_w(8, 0, 10);
            place_of(9, f + " table");
            ldrsw_x(8, 9, 8);
            add_reg(9, 8, 9);
            br(9);
            rodata(f + " table", 4, 0, f + " table", cases(f, 5));
        });

        label("spilled");                                                                                        // clang -O0
        sub(31, 31, 16);
        str_w(0, 31, 12);
        ldr_w(8, 31, 12);
        mov_w(8, 8);
        str(8, 31, 0);
        subs_w(8, 8, 4);
        b_cond("spilled default", HI);
        ldr(11, 31, 0);
        place_of(10, "spilled table");
        ldrsw_x(9, 10, 11);
        add_reg(9, 9, 10);
        br(9);
        rodata("spilled table", 4, 0, "spilled table", cases("spilled", 5));
        for (uint32_t k = 0; k < 5; ++k) { label("spilled " + std::to_string(k)); movz(0, 100 + k); add(31, 31, 16); ret(); }
        label("spilled default");
        movz(0, 0);
        add(31, 31, 16);
        ret();
        label("spilled end");
        forms.push_back({"spilled", 5});

        // both(n, on): the cases count only when `on` is not 0
        label("both");
        cmp_w(1, 0);
        ccmp_w(0, 5, 2, NE);
        b_cond("both default", HI);
        place_of(9, "both table");
        ldrb_w(8, 9, 0);
        adr(10, "both 0");
        add_lsl(8, 10, 8, 2);
        br(8);
        rodata("both table", 1, 2, "both 0", cases("both", 6));
        write_cases("both", 6);

        // run(const uint8_t* program): a machine with one register. 0: +1, 1: *2, 2: calls `three`, 3: skips an operation, 4: ends. Tables and places are made before the loop.
        label("run");
        stp_pre(29, 30, 31, -48);
        stp(19, 20, 31, 16);
        stp(21, 22, 31, 32);
        mov(19, 0);
        movz(22, 0);
        place_of(20, "run table");
        adr(21, "run 0");
        label("run loop");
        ldrb(8, 19);
        add(19, 19, 1);
        cmp_w(8, 4);
        b_cond("run bad", HI);
        ldrb_x(8, 20, 8);
        add_lsl(8, 21, 8, 2);
        br(8);
        label("run 0"); add(22, 22, 1); b("run loop");
        label("run 1"); add_reg(22, 22, 22); b("run loop");
        label("run 2"); mov(0, 22); bl("three"); mov(22, 0); b("run loop");
        label("run 3"); add(19, 19, 1); b("run loop");
        label("run bad"); movz(22, 9999);
        label("run 4");
        mov(0, 22);
        ldp(21, 22, 31, 32);
        ldp(19, 20, 31, 16);
        ldp_post(29, 30, 31, 48);
        ret();
        label("run end");
        rodata("run table", 1, 2, "run 0", cases("run", 5));
        label("three");
        add_lsl(0, 0, 0, 1);
        ret();

        // threaded(const uint8_t* program): the same, with goto *labels[*program++] behind every operation, and nothing that counts the labels
        label("threaded");
        place_of(9, "threaded labels");
        movz(1, 0);
        next_label();
        label("threaded 0"); add(1, 1, 1); next_label();
        label("threaded 1"); add_reg(1, 1, 1); next_label();
        label("threaded 2"); mov(0, 1); ret();
        label("threaded end");
        pointers("threaded labels", cases("threaded", 3));
        pointers("not a label", {"three"});

        // choose(n, function table): a call that ends the function
        label("choose");
        place_of(9, "functions");
        ldr_index(8, 9, 0);
        mov(0, 1);
        br(8);
        label("choose end");
        pointers("functions", {"three", "minus", "three"});
        label("minus");
        sub(0, 0, 1);
        ret();
    }
    Program made() {
        std::vector<std::pair<std::string, std::string>> functions{{"told", ""}, {"run", "run end"}, {"threaded", "threaded end"}, {"choose", "choose end"}, {"both", ""}};
        for (const Form& f : forms) functions.push_back({f.name, f.name + " end"});
        return program(functions, "guest");
    }
private:
    static std::vector<std::string> cases(const std::string& f, uint32_t count) { std::vector<std::string> out; for (uint32_t k = 0; k < count; ++k) out.push_back(f + " " + std::to_string(k)); return out; }
    void write_cases(const std::string& f, uint32_t count) {
        for (uint32_t k = 0; k < count; ++k) { label(f + " " + std::to_string(k)); movz(0, 100 + k); ret(); }
        label(f + " default");
        movz(0, 0);
        ret();
        label(f + " end");
    }
    template <class F> void form(const std::string& f, uint32_t count, uint32_t first, const F& body) {
        label(f);
        if (first) sub_w(3, 0, first);
        cmp_w(first ? 3 : 0, count - 1);
        b_cond(f + " default", HI);
        body(f);
        write_cases(f, count);
        forms.push_back({f, count, first});
    }
    void next_label() {
        ldrb(8, 0);
        add(0, 0, 1);
        ldr_index(8, 9, 8);
        br(8);
    }
};

}  // namespace a64_test
