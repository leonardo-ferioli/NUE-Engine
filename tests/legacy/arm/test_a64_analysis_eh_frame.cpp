// Unwind tables, made by hand after the Linux Standard Base and the Itanium C++ ABI: starts and sizes of functions, landing pads, and what happens when a table is damaged.
#include "a64/switches/analysis.hpp"

using namespace a64_test;

namespace {

struct Bytes {
    std::vector<uint8_t> b;
    uint32_t here() const { return kRodata + uint32_t(b.size()); }
    void u8(uint32_t v) { b.push_back(uint8_t(v)); }
    void u32(uint32_t v) { for (int k = 0; k < 4; ++k) u8(v >> (8 * k)); }
    void u64(uint64_t v) { u32(uint32_t(v)); u32(uint32_t(v >> 32)); }
    void uleb(uint32_t v) { for (; v >= 128; v >>= 7) u8(v | 128); u8(v); }
    void text(const char* s) { do u8(uint8_t(*s)); while (*s++); }
    void put(uint32_t at, uint32_t v) { for (int k = 0; k < 4; ++k) b[at - kRodata + k] = uint8_t(v >> (8 * k)); }
};
struct Call { std::string from, to, pad; };                                         // exceptions of the calls between two labels land at pad, or go on when it is ""
struct Record { std::string start, end; std::vector<Call> calls; };
struct Form {
    bool index = true;                                                              // .eh_frame_hdr has its sorted list
    bool wide = false;                                                              // records with lengths of 64 bits
    bool numbers = false;                                                           // the table of calls has words instead of ULEB128, and names the base of its pads
};

// .eh_frame_hdr, .eh_frame, .gcc_except_table, one behind the other.
std::vector<uint8_t> tables(const Guest& g, const std::vector<Record>& records, Form form) {
    Bytes t;
    t.u8(1);
    t.u8(0x1B);                                                                     // pcrel sdata4
    t.u8(form.index ? 0x03 : 0xFF);                                                 // udata4
    t.u8(form.index ? 0x3B : 0xFF);                                                 // datarel sdata4
    const uint32_t frames_at = t.here();
    t.u32(0);
    uint32_t index = 0;
    if (form.index) {
        t.u32(uint32_t(records.size()));
        index = t.here();
        for (size_t k = 0; k < records.size() * 2; ++k) t.u32(0);
    }
    t.put(frames_at, t.here() - frames_at);
    const auto begin = [&] { if (form.wide) { t.u32(0xFFFFFFFF); t.u64(0); } else t.u32(0); return t.here(); };
    const auto finish = [&](uint32_t body) {
        while ((t.here() - body) % 8) t.u8(0);                                      // DW_CFA_nop
        t.put(form.wide ? body - 8 : body - 4, t.here() - body);
    };
    const auto id = [&](uint32_t v) { if (form.wide) t.u64(v); else t.u32(v); };
    uint32_t common[2], personality = 0;
    for (const bool throws : {false, true}) {
        const uint32_t start = t.here(), body = begin();
        common[throws] = start;
        id(0);
        t.u8(1);
        t.text(throws ? "zPLR" : "zR");
        t.uleb(4);
        t.u8(0x78);                                                                 // -8
        t.u8(30);
        t.uleb(throws ? 7 : 1);
        if (throws) { t.u8(0x9B); personality = t.here(); t.u32(0); t.u8(0x1B); }   // the personality: indirect
        t.u8(0x1B);
        for (const uint32_t v : {0x0C, 31, 0}) t.u8(v);                             // the frame begins at sp
        finish(body);
    }
    t.put(personality, kData - personality);
    std::vector<uint32_t> to_table;
    for (size_t k = 0; k < records.size(); ++k) {
        const Record& r = records[k];
        const bool throws = !r.calls.empty();
        const uint32_t start = t.here(), body = begin(), f = g.offset(r.start);
        id(body - common[throws]);
        t.u32(f - t.here());
        t.u32(g.offset(r.end) - f);
        t.uleb(throws ? 4 : 0);
        to_table.push_back(t.here());
        if (throws) t.u32(0);
        finish(body);
        if (form.index) { t.put(index + uint32_t(k) * 8, f - kRodata); t.put(index + uint32_t(k) * 8 + 4, start - kRodata); }
    }
    t.u32(0);
    for (size_t k = 0; k < records.size(); ++k) {
        const Record& r = records[k];
        if (r.calls.empty()) continue;
        t.put(to_table[k], t.here() - to_table[k]);
        const uint32_t f = g.offset(r.start);
        if (form.numbers) { t.u8(0x1B); t.u32(f - t.here()); }                      // @LPStart
        else t.u8(0xFF);
        t.u8(0xFF);                                                                 // no types
        t.u8(form.numbers ? 0x03 : 0x01);
        Bytes rows;
        for (const Call& c : r.calls) {
            for (const uint32_t v : {g.offset(c.from) - f, g.offset(c.to) - g.offset(c.from), c.pad.empty() ? 0 : g.offset(c.pad) - f}) { if (form.numbers) rows.u32(v); else rows.uleb(v); }
            rows.uleb(0);
        }
        t.uleb(uint32_t(rows.b.size()));
        t.b.insert(t.b.end(), rows.b.begin(), rows.b.end());
    }
    return t.b;
}

// Three functions, of which nothing calls the last two.
struct Example : Guest {
    std::vector<Record> records;
    Example() {
        label("throws");
        cbz(0, "fine");
        bl("raise");
        label("fine");
        ret();
        label("throws end");
        label("f");
        stp_pre(29, 30, 31, -32);
        str(19, 31, 16);
        label("try 1");
        bl("throws");
        label("try 1 end");
        movz(0, 1);
        label("try 2");
        bl("throws");
        label("try 2 end");
        label("out");
        ldr(19, 31, 16);
        ldp_post(29, 30, 31, 32);
        ret();
        label("pad 1");                                                             // destroys something and goes on unwinding
        mov(19, 0);
        bl("throws");
        mov(0, 19);
        bl("resume");
        label("pad 2");                                                             // catch
        bl("throws");
        b("out");
        label("f end");
        label("raise");                                                             // not in the tables: written in assembler
        b("raise");
        label("resume");
        b("resume");
        records = {{"throws", "throws end", {}}, {"f", "f end", {{"try 1", "try 1 end", "pad 1"}, {"try 1 end", "try 2", ""}, {"try 2", "try 2 end", "pad 2"}}}};
    }
    Program made(Form form = {}, size_t cut = ~size_t(0)) {
        rodata_bytes() = tables(*this, records, form);
        if (cut < rodata_bytes().size()) rodata_bytes().resize(cut);
        Program p = program();
        p.eh_frame_header = kRodata;
        return p;
    }
};

}  // namespace

TEST_CASE(starts_sizes_and_landing_pads) {
    Example g;
    for (const bool index : {true, false}) for (const bool wide : {false, true}) for (const bool numbers : {false, true}) {
        const Found r = analysed(g.made({index, wide, numbers}));
        CHECK(r.clean());
        CHECK(same(r.starts(), places(g, {"throws", "f", "raise", "resume"})));
        CHECK_EQ(r.size(g.offset("throws")), g.offset("throws end") - g.offset("throws"));
        CHECK_EQ(r.size(g.offset("f")), g.offset("f end") - g.offset("f"));
        CHECK(same(r.resumes(g.offset("f")), places(g, {"pad 1", "pad 2"})));
        CHECK(r.resumes(g.offset("throws")).empty());
        for (const char* const f : {"throws", "f", "raise", "resume"}) CHECK(r.has(g.offset(f)) && !r.at(g.offset(f))->guess);
        CHECK(r.has(g.offset("resume")) && !r.at(g.offset("resume"))->returns);
    }
}
TEST_CASE(what_is_told_wins) {
    Example g;
    Options o;
    o.functions[g.offset("f")] = g.offset("pad 2") - g.offset("f");
    const Found r = analysed(g.made(), o);
    CHECK_EQ(r.size(g.offset("f")), g.offset("pad 2") - g.offset("f"));
    CHECK(r.problem(fmt::format("land at {:X}, outside the function", g.offset("pad 2"))));
}
// Every length that a file can be cut to: always a sentence, and never a function that is not there.
TEST_CASE(cut_off) {
    Example g;
    for (const bool index : {true, false}) {
        const size_t whole = tables(g, g.records, {index, false, false}).size();
        size_t quiet = 0;
        for (size_t n = 0; n < whole; ++n) {
            const Found r = analysed(g.made({index, false, false}, n));
            if (r.unit.problems.empty() && !r.note("the file may be cut there")) { ++quiet; std::printf("  %zu of %zu bytes, and no problem\n", n, whole); }
            for (const auto& [o, f] : r.analysis.functions) {
                const bool real = o == g.offset("throws") || o == g.offset("f") || o == g.offset("raise") || o == g.offset("resume") || f.guess;
                CHECK(real);
            }
        }
        CHECK_EQ(quiet, size_t(0));
    }
}
// Every byte with other values in it.
TEST_CASE(damaged) {
    Example g;
    for (const bool index : {true, false}) {
        const Program good = g.made({index, false, false});
        const size_t segment = 1;
        CHECK_STR(good.segments[segment].name.c_str(), ".rodata");
        size_t noticed = 0, tried = 0;
        for (size_t at = 0; at < good.segments[segment].bytes.size(); ++at) for (const uint32_t change : {0x01u, 0x80u, 0xFFu}) {
            Program p = good;
            p.segments[segment].bytes[at] ^= uint8_t(change);
            const Found r = analysed(std::move(p));
            ++tried;
            noticed += !r.unit.problems.empty();
            for (const auto& [o, f] : r.analysis.functions) {
                const bool sound = !(o & 3) && f.size && !(f.size & 3) && std::all_of(f.resumes.begin(), f.resumes.end(), [&f = f](uint32_t to) { return f.contains(to) && !(to & 3); });
                CHECK(sound);
            }
        }
        std::printf("  %zu of %zu damages are noticed\n", noticed, tried);
        CHECK(noticed * 5 > tried);                                                 // the rest are numbers that are possible as well
    }
}
TEST_CASE(a_header_that_leads_nowhere) {
    Guest g;
    g.label("f");
    g.ret();
    Program p = g.program({{"f", ""}});
    p.eh_frame_header = 0x5000000;
    CHECK(analysed(p).problem("unwind tables: "));
    p.eh_frame_header = 4;                                                          // zeros
    const Found r = analysed(p);
    CHECK(r.problem("version 0 of the index"));
    CHECK(r.has(g.offset("f")));
}

TEST_MAIN_BEGIN
RUN(starts_sizes_and_landing_pads);
RUN(what_is_told_wins);
RUN(cut_off);
RUN(damaged);
RUN(a_header_that_leads_nowhere);
TEST_MAIN_END
