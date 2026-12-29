// A disc that was taken apart, as the game's own code reads it: by offsets, across files, from several threads; with files that a mod has changed, and without a table.
#include "disc_files.hpp"
#include "nue_test.h"

#include <atomic>
#include <thread>

using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {

void whole(Disc& disc, const Bytes& image) {
    const size_t steps[] = {image.size(), 0x8000, 0x1234, 32};
    for (const size_t step : steps) {
        bool all = true;
        for (size_t at = step == 32 ? 0xFF00 : 0; at < (step == 32 ? 0x20100 : image.size()); at += step) {
            const size_t n = std::min(step, image.size() - at);
            all &= read(disc, at, n) == Bytes(image.begin() + std::ptrdiff_t(at), image.begin() + std::ptrdiff_t(at + n));
        }
        CHECK(all);
    }
}

TEST_CASE(header) {
    for (const bool wii : {false, true}) {
        const TestDisc t(wii);
        DiscHeader h;
        std::string error;
        CHECK(parse_disc_header(t.boot, h, &error));
        CHECK_STR(error.c_str(), "");
        CHECK_STR(h.game, "GTST");
        CHECK_STR(h.maker, "01");
        CHECK_STR(h.title.c_str(), "A disc for tests");
        CHECK(h.disc == 1 && h.version == 2 && h.streaming == 1 && h.stream_buffer == 10 && h.wii == wii);
        CHECK_EQ(h.dol_offset, 0x3000u);
        CHECK_EQ(h.fst_offset, 0x4000u);
        CHECK_EQ(h.fst_size, uint32_t(t.fst().size()));
        CHECK_EQ(h.fst_max_size, h.fst_size + 0x100);
    }
    const TestDisc t;
    const struct { const char* what; size_t at; uint32_t value; } all[] = {
        {"no magic", 0x1C, 0}, {"a program in the header", 0x420, 0x2400}, {"a table in the header", 0x424, 0}, {"no table", 0x428, 0}, {"a table larger than the memory", 0x428, 0x1800001},
    };
    for (const auto& d : all) {
        Bytes bad = t.boot;
        put32(bad, d.at, d.value);
        DiscHeader h;
        std::string error;
        CHECK(!parse_disc_header(bad, h, &error) && error.starts_with("boot.bin: "));
    }
    DiscHeader h;
    CHECK(!parse_disc_header(std::span(t.boot).first(0x43F), h, nullptr));
    Bytes distant = TestDisc(true).boot;
    put32(distant, 0x424, 0x40000000);                                  // times 4 it is more than a 32-bit number holds
    CHECK(!parse_disc_header(distant, h, nullptr));
    Bytes smaller = t.boot;
    put32(smaller, 0x42C, 0);
    CHECK(parse_disc_header(smaller, h, nullptr) && h.fst_max_size == h.fst_size);
}

TEST_CASE(folder) {
    for (const bool wii : {false, true}) {
        const TemporaryFolder at("nue_dol_loader_disc");
        const TestDisc t(wii);
        t.extract(at);                                              // its files have other letters than the table, large for small
        std::string error;
        const std::unique_ptr<Disc> d = open_folder(at.name(), t.shift(), &error);
        CHECK_STR(error.c_str(), "");
        CHECK(d != nullptr);
        if (!d) continue;
        CHECK(same(d->boot(), t.boot) && same(d->bi2(), t.bi2) && same(d->dol(), t.dol) && same(d->fst(), t.fst()));
        whole(*d, t.image());
        CHECK(holds(*d, t.shift(), "DATA/one.bin", t.files[0].bytes) && holds(*d, t.shift(), "zero.txt", {}));

        // Behind the last file there is nothing up to the end of the disc, and then no disc.
        const uint64_t end = wii ? 8511160320 : 1459978240;
        CHECK(read(*d, 0x30000, 64) == Bytes(64) && read(*d, end - 32, 32) == Bytes(32));
        bool done = true;
        read(*d, end - 32, 33, &done);
        CHECK(!done);
        read(*d, ~uint64_t(0) - 8, 32, &done);
        CHECK(!done);
        read(*d, end, 0, &done);
        CHECK(done);
    }
}

TEST_CASE(threads) {
    const TemporaryFolder at("nue_dol_loader_threads");
    TestDisc t;
    t.table = {{true, "", 0, 0, 0, 41}};
    t.files.clear();
    for (uint32_t n = 0; n < 40; ++n) {                             // more files than are kept open
        const std::string name = "f" + std::to_string(n);
        t.files.push_back({name, name, 0x10000 + n * 0x400, pattern(0x3F0 + n % 16, 100 + n)});
        t.table.push_back({false, name, t.files.back().offset, uint32_t(t.files.back().bytes.size()), 0, n + 2});
    }
    put32(t.boot, 0x428, uint32_t(t.fst().size()));
    t.extract(at);
    const Bytes image = t.image();
    std::string error;
    const std::unique_ptr<Disc> d = open_folder(at.name() + "/", 0, &error);
    CHECK_STR(error.c_str(), "");
    if (!d) return;
    std::atomic<uint32_t> wrong = 0;
    std::vector<std::thread> threads;
    for (uint32_t k = 0; k < 4; ++k)
        threads.emplace_back([&, k] {
            uint32_t v = k * 7919 + 1;
            for (int n = 0; n < 1500; ++n) {
                v = v * 1664525u + 1013904223u;
                const size_t from = 0x10000 + (v >> 8) % (40 * 0x400 - 0x900), size = 1 + (v >> 3) % 0x900;
                Bytes b(size);
                if (!d->read(from, b) || !std::equal(b.begin(), b.end(), image.begin() + std::ptrdiff_t(from))) ++wrong;
            }
        });
    for (std::thread& th : threads) th.join();
    CHECK_EQ(wrong.load(), 0u);
}

// What a mod does: files of other sizes, a longer program, a file that is gone, one that is new.
TEST_CASE(changed) {
    for (const bool wii : {false, true}) {
        const TemporaryFolder at("nue_dol_loader_changed");
        const TestDisc t(wii);
        t.extract(at);
        const Bytes larger = pattern(0x12345, 20), smaller = pattern(0x1000, 21), filled = pattern(5, 22);
        at.write("files/Data/ONE.bin", larger);
        at.write("files/opening.bnr", smaller);
        at.write("files/zero.txt", filled);
        at.remove("files/Data/two.BIN");
        at.write("files/Data/new.bin", filled);
        DolFile longer;
        longer.text.push_back({0x80003100, pattern(0x2000, 23)});   // the table lies 0x1000 bytes behind the program
        longer.entry = 0x80003100;
        at.write("sys/main.dol", longer.write());
        std::string error;
        const std::unique_ptr<Disc> d = open_folder(at.name(), t.shift(), &error);
        CHECK_STR(error.c_str(), "");
        if (!d) continue;
        CHECK(holds(*d, t.shift(), "data/one.bin", larger) && holds(*d, t.shift(), "opening.bnr", smaller) && holds(*d, t.shift(), "zero.txt", filled));
        std::vector<FstEntry> table;
        CHECK(parse_fst(d->fst(), t.shift(), table, nullptr) && table.size() == 6);
        CHECK(table[2].offset >= 0x2A000 && table[2].offset % 0x8000 == 0);         // behind the others, and what did not grow stays
        CHECK(table[4].offset == 0x28000 && find_entry(table, "data/new.bin") == -1);
        bool done = true;
        read(*d, 0x20000, 0x40, &done);                             // the file that is gone
        CHECK(!done);
        read(*d, 0x20040, 0x40, &done);
        CHECK(done);

        DiscHeader h;
        CHECK(parse_disc_header(d->boot(), h, nullptr) && h.dol_offset > 0x2A000 && same(d->dol(), longer.write()));
        CHECK(read(*d, h.dol_offset, d->dol().size()) == longer.write());
        CHECK(same(d->fst(), read(*d, h.fst_offset, h.fst_size)) && same(d->boot(), read(*d, 0, 0x440)));
    }
}

// Names that no host has as the disc writes them: the file that is left, and has the size, is it.
TEST_CASE(other_names) {
    const TemporaryFolder at("nue_dol_loader_names");
    TestDisc t;
    const Bytes a = pattern(0x100, 30), b = pattern(0x200, 31), c = pattern(0x200, 32);
    t.table = {{true, "", 0, 0, 0, 7}, {true, "\x83\x65\x83\x58\x83\x67", 0, 0, 0, 3}, {false, "a?.bin", 0x10000, 0x100, 1, 3}, {true, "same", 0, 0, 0, 6}, {false, "\x81\x40.bin", 0x18000, 0x200, 3, 5},
               {false, "\x81\x41.bin", 0x20000, 0x200, 3, 6}, {false, "gone.bin", 0x28000, 0x100, 0, 7}};
    t.files = {{"", "tesuto/a_.bin", 0x10000, a}, {"", "same/1.bin", 0x18000, b}, {"", "same/2.bin", 0x20000, c}, {"", "left.bin", 0x28000, a}};
    put32(t.boot, 0x428, uint32_t(t.fst().size()));
    t.extract(at);
    std::string error;
    const std::unique_ptr<Disc> d = open_folder(at.name(), 0, &error);
    CHECK_STR(error.c_str(), "");
    if (!d) return;
    CHECK(read(*d, 0x10000, 0x100) == a);
    bool done = true;
    read(*d, 0x18000, 0x200, &done);                                // two files could be it
    CHECK(!done);
    done = true;
    read(*d, 0x28000, 0x100, &done);                                // an ordinary name: a file with another one is not it
    CHECK(!done);
}

TEST_CASE(made_table) {
    for (const bool wii : {false, true}) {
        const TemporaryFolder at("nue_dol_loader_made");
        TestDisc t(wii);
        for (size_t n = 0x420; n < 0x430; ++n) t.boot[n] = 0;       // nobody knows yet where anything will be
        t.extract(at, false);
        at.write("files/b/c/deep.bin", pattern(3, 40));
        at.write("files/B.TXT", pattern(0x8001, 41));
        std::string error;
        const std::unique_ptr<Disc> d = open_folder(at.name(), t.shift(), &error);
        CHECK_STR(error.c_str(), "");
        if (!d) continue;
        for (const DiscFile& f : t.files) CHECK(holds(*d, t.shift(), f.path.c_str(), f.bytes));
        CHECK(holds(*d, t.shift(), "b/c/deep.bin", pattern(3, 40)) && holds(*d, t.shift(), "b.txt", pattern(0x8001, 41)));
        std::vector<FstEntry> table;
        CHECK(parse_fst(d->fst(), t.shift(), table, nullptr) && table.size() == 10);
        const char* const order[] = {"", "b", "c", "deep.bin", "B.TXT", "Data", "ONE.bin", "two.BIN", "opening.bnr", "zero.txt"};
        for (size_t n = 0; n < table.size() && n < 10; ++n) CHECK_STR(table[n].name.c_str(), order[n]);
        for (const FstEntry& e : table) CHECK(e.directory || e.offset % 0x8000 == 0);

        DiscHeader h;
        CHECK(parse_disc_header(d->boot(), h, nullptr) && h.wii == wii && h.fst_size == d->fst().size());
        CHECK(same(d->dol(), read(*d, h.dol_offset, d->dol().size())) && same(d->fst(), read(*d, h.fst_offset, h.fst_size)));
        CHECK(read(*d, 0x2440, t.loader.size()) == t.loader && read(*d, 0x440, 0x2000) == t.bi2);
    }
}

TEST_CASE(refused) {
    const auto refused = [](const char* file, const Bytes* bytes, const char* what, unsigned shift = 0) {
        const TemporaryFolder at("nue_dol_loader_refused");
        TestDisc().extract(at);
        if (file && bytes) at.write(file, *bytes);
        else if (file) at.remove(file);
        std::string error;
        const bool open = open_folder(at.name(), shift, &error) != nullptr;
        if (open || error.find(what) == std::string::npos) std::printf("  %s: \"%s\", not \"%s\"\n", file ? file : "all", error.c_str(), what);
        CHECK(!open && error.find(what) != std::string::npos);
    };
    refused("sys/main.dol", nullptr, "main.dol: there is no such file");
    refused("sys/boot.bin", nullptr, "boot.bin: there is no such file");
    refused("sys/bi2.bin", nullptr, "bi2.bin: there is no such file");
    const TestDisc t;
    Bytes boot = t.boot, table = t.fst();
    const Bytes few(0x100), wii = TestDisc(true).boot;
    refused("sys/boot.bin", &few, "sys/boot.bin has 256 bytes");
    refused("sys/bi2.bin", &few, "sys/bi2.bin 256");
    refused("sys/main.dol", &few, "DOL: ");
    refused("sys/boot.bin", &wii, "a disc of the Wii");
    refused(nullptr, nullptr, "a disc of the GameCube", 2);
    refused(nullptr, nullptr, "offsets divided by 2", 1);
    put32(boot, 0x1C, 0);
    refused("sys/boot.bin", &boot, "boot.bin: the numbers");
    put32(table, 12, 0x00FFFFFF);
    refused("sys/fst.bin", &table, "fst.bin: the name");
    table = t.fst();
    table.resize(0xD000);                                           // over the first file
    refused("sys/fst.bin", &table, "there is no room for them");
    std::string error;
    CHECK(!open_folder("nue_dol_loader_nowhere", 0, &error) && error.find("no such file") != std::string::npos);
    CHECK(!open_folder("nue_dol_loader_nowhere", 0, nullptr));
}
}  // namespace

TEST_MAIN_BEGIN
RUN(header);
RUN(folder);
RUN(threads);
RUN(changed);
RUN(other_names);
RUN(made_table);
RUN(refused);
TEST_MAIN_END
