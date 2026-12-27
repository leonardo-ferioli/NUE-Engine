// The description of a program survives its folder, whatever its names are; what is damaged is refused with its line; a large one is read quickly. A stop goes to the handler.
#include "nue_legacy/arm/program.hpp"
#include "nue_legacy/arm/stop.hpp"
#include "nue_test.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>

using namespace nue::legacy::arm;

TEST_CASE(round_trip) {
    Program p;
    p.name = "ov029";
    p.isa = Isa::V5TE;
    p.processor = 1;
    p.overlay = 29;
    p.entry = 0x02000801;
    p.id = {0, 0xAB, 0xFF};
    Segment s;
    s.name = "code in fast memory";
    s.address = 0x01FF8000;
    s.size = 0x20;
    s.execute = true;
    s.bytes = {1, 2, 3, 4};
    s.stored_at = 0x02001000;
    p.segments.push_back(s);
    s.name.clear();
    s.address = 0x02100000;
    s.execute = false;
    s.write = true;
    s.stored_at = kNowhere;
    p.segments.push_back(s);
    p.functions = {{0x01FF8000, 0, "a name with spaces", false}, {0x01FF8001, 4, "", true}};
    p.imports = {{0x10, "sdk", "_ZN2nn2os4WaitEv", false, true}, {0x18, "", "stdout", true, false}};
    p.pointers = {{0x02100000, 0x01FF8001}};
    p.data = {{0x01FF8002, 2, "padding"}};
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "nue_test_arm_program";
    std::string error;
    CHECK(save(p, folder, &error));
    Program q;
    CHECK(load(folder, q, &error));
    CHECK_STR(q.name.c_str(), "ov029");
    CHECK(q.isa == p.isa && q.processor == 1 && q.overlay == 29 && q.entry == p.entry && q.eh_frame_header == kNowhere && q.id == p.id);
    CHECK_EQ(q.segments.size(), 2u);
    CHECK_STR(q.segments[0].name.c_str(), "code in fast memory");
    CHECK(q.segments[0].bytes == p.segments[0].bytes && q.segments[0].stored_at == 0x02001000 && q.segments[1].write && q.segments[1].stored_at == kNowhere);
    CHECK(q.functions.size() == 2 && q.functions[0].name == "a name with spaces" && q.functions[1].guess && q.functions[1].size == 4);
    CHECK(q.imports.size() == 2 && q.imports[0].weak && q.imports[0].name == "_ZN2nn2os4WaitEv" && q.imports[1].data && q.imports[1].library.empty());
    CHECK(q.pointers.size() == 1 && q.pointers[0].target == 0x01FF8001 && q.data.size() == 1 && q.data[0].note == "padding");
    CHECK_EQ(code_hash(q), code_hash(p));
    CHECK_EQ(q.bytes(0x01FF8001, 3).size(), 3u);
    CHECK(q.bytes(0x01FF8002, 4).empty() && q.find(0x02000000) == nullptr);
    std::filesystem::remove_all(folder);
    CHECK(!load(folder, q, &error) && !error.empty());
}

// The folder of one test, gone when it ends.
struct Folder {
    std::filesystem::path path;
    explicit Folder(const char* name) : path(std::filesystem::temp_directory_path() / name) { std::filesystem::remove_all(path); }
    ~Folder() { std::error_code code; std::filesystem::remove_all(path, code); }
    void write(const char* file, const std::string& text) const { std::ofstream(path / file, std::ios::binary) << text; }
    std::string read(const char* file) const { std::ifstream in(path / file, std::ios::binary); return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()}; }
};
static Program small() {
    Program p;
    p.name = "small";
    p.isa = Isa::V4T;
    Segment s;
    s.name = "rom";
    s.address = 0x08000000;
    s.size = 0x10;
    s.execute = true;
    s.bytes = {1, 2, 3};
    p.segments.push_back(s);
    p.functions = {{0x08000000, 2, "start", false}};
    return p;
}

// Names are whatever a file of the console has.
TEST_CASE(names) {
    const Folder folder("nue_test_arm_program_names");
    const std::vector<std::string> names = {"", "-", " ", " a", "a ", "two  spaces", "line\nbreak", "back\\slash", "\\x41", "\\", "tab\there", "\r", std::string("nul\0l", 5), "\x7F\xC3\xA9", "- -"};
    Program p = small();
    for (const std::string& n : names) {
        p.functions.push_back({1, 0, n, false});
        p.imports.push_back({2, n, n, false, false});
        p.data.push_back({3, 4, n});
        p.segments[0].name = n;
        std::string error;
        Program q;
        const bool good = save(p, folder.path, &error) && load(folder.path, q, &error);
        if (!good) std::printf("  %s\n", error.c_str());
        CHECK(good && q.segments.size() == 1 && q.segments[0].name == n && !q.functions.empty() && q.functions.back().name == n);
        CHECK(!q.imports.empty() && q.imports.back().library == n && q.imports.back().name == n && !q.data.empty() && q.data.back().note == n);
    }
}

static bool refused(const Folder& folder, const std::string& text, const char* line, const char* why) {
    folder.write("program.txt", text);
    Program q;
    std::string error;
    const bool loaded = load(folder.path, q, &error);
    const bool good = !loaded && error.find("program.txt" + std::string(line) + ": ") != std::string::npos && error.find(why) != std::string::npos;
    if (!good) std::printf("  expected %s: %s\n  said \"%s\"\n", line, why, error.c_str());
    return good;
}
TEST_CASE(damaged) {
    const Folder folder("nue_test_arm_program_damaged");
    std::string error;
    CHECK(save(small(), folder.path, &error));
    const std::string good = folder.read("program.txt"), image = folder.read("image.bin");
    CHECK_STR(good.c_str(), "nue-arm-program 1\nisa v4t\nname small\nrelocatable 0\nprocessor 0\noverlay -\nentry ffffffffffffffff\neh_frame_header ffffffffffffffff\nid -\n"
                            "segment 8000000 10 3 x- ffffffffffffffff rom\nfunction 8000000 2 start\n");
    const std::string head = "nue-arm-program 1\nisa v4t\n";
    const std::string segment = "segment 8000000 10 3 x- ffffffffffffffff rom\n";
    Program q;
    folder.write("program.txt", head + "\r\n" + segment + "function 8000000 2 start\r\n\n");              // edited by hand on Windows
    CHECK(load(folder.path, q, &error) && q.functions.size() == 1 && q.functions[0].name == "start");
    CHECK(refused(folder, "", "", "empty"));
    CHECK(refused(folder, "nue-arm-program 2\n" + good, ":1", "write it again"));
    CHECK(refused(folder, "nue-arm-program 1\nisa v9\n", ":2", "unknown processor v9"));
    CHECK(refused(folder, "nue-arm-program 1\n" + segment, "", "no line `isa`"));
    CHECK(refused(folder, head + segment + "function 8000000\n", ":4", "function: not an address and a size"));
    CHECK(refused(folder, head + segment + "function 80000g0 0 x\n", ":4", "function"));
    CHECK(refused(folder, head + segment + "function 12345678123456781 0 x\n", ":4", "function"));
    CHECK(refused(folder, head + segment + "guess -1 0 x\n", ":4", "guess"));
    CHECK(refused(folder, head + segment + "\n\npointer 1 2 3\n", ":6", "pointer: not two addresses"));
    CHECK(refused(folder, head + segment + "import 1 q- lib name\n", ":4", "import"));
    CHECK(refused(folder, head + segment + "data 1\n", ":4", "data"));
    CHECK(refused(folder, head + "overlay one\n", ":3", "not the number of an overlay"));
    CHECK(refused(folder, head + "overlay 99999999999\n", ":3", "not the number of an overlay"));
    CHECK(refused(folder, head + "id 123\n", ":3", "pairs"));
    CHECK(refused(folder, head + "relocatable 2\n", ":3", "neither 0 nor 1"));
    CHECK(refused(folder, head + "entry\n", ":3", "not an address"));
    CHECK(refused(folder, head + "sections 4\n", ":3", "unknown word sections"));
    CHECK(refused(folder, head + "segment 8000000 2 3 x- 0 rom\n", ":3", "more bytes than memory"));
    CHECK(refused(folder, head + "segment 8000000 10 3 xx 0 rom\n", ":3", "flags"));
    CHECK(refused(folder, head + "segment ffffff00 101 3 x- 0 rom\n", ":3", "outside the processor's memory"));
    CHECK(refused(folder, head + "segment 8000000 ffff 4 x- 0 rom\n", ":3", "image.bin ends inside this segment"));
    CHECK(refused(folder, "nue-arm-program 1\nisa a64\nsegment ffffffffffffff00 101 3 x- 0 rom\n", ":3", "outside the processor's memory"));
    folder.write("program.txt", good);
    folder.write("image.bin", image + "more");
    CHECK(!load(folder.path, q, &error) && error.find("image.bin: 4 bytes more") != std::string::npos);
    std::filesystem::remove(folder.path / "image.bin");
    CHECK(!load(folder.path, q, &error) && error.find("image.bin") != std::string::npos);

    folder.write("a file", "");                                             // where a folder cannot be made
    CHECK(!save(small(), folder.path / "a file", &error) && error.find("a file") != std::string::npos);
}

// Loaders and generated code compare it, so it must be the same everywhere and see every byte of the code, and nothing else.
TEST_CASE(hash) {
    constexpr uint64_t kKnown = 0xB7B9552456312393;                         // of these three bytes at 0x08000000, worked out elsewhere
    Program p = small();
    CHECK(code_hash(p) == kKnown);
    p.name = "other";
    p.entry = 0;
    p.functions.clear();
    p.segments[0].name = "text";
    p.segments[0].size = 0x100;
    Segment data;
    data.address = 0x02000000;
    data.write = true;
    data.size = 4;
    data.bytes = {9, 9, 9, 9};
    p.segments.push_back(data);
    CHECK(code_hash(p) == kKnown);
    p.segments[0].bytes[2] = 4;
    CHECK(code_hash(p) != kKnown);
    p.segments[0].bytes[2] = 3;
    p.segments[0].address += 4;
    CHECK(code_hash(p) != kKnown);
    CHECK(code_hash(Program()) == 0xCBF29CE484222325ull);
}

// As large as the largest titles: a hundred thousand functions with names, twice as many pointers.
TEST_CASE(large) {
    const Folder folder("nue_test_arm_program_large");
    Program p = small();
    p.isa = Isa::A64;
    p.segments[0].bytes.assign(16 << 20, 0xA5);
    p.segments[0].size = p.segments[0].bytes.size();
    for (uint32_t n = 0; n < 100000; ++n) p.functions.push_back({0x08000000 + uint64_t(n) * 160, 160, "_ZN4game6system5World6updateEf_" + std::to_string(n), n % 5 == 0});
    for (uint32_t n = 0; n < 200000; ++n) p.pointers.push_back({0x09000000 + uint64_t(n) * 8, 0x08000000 + uint64_t(n) * 80});
    std::string error;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    CHECK(save(p, folder.path, &error));
    const auto saved = Clock::now();
    Program q;
    CHECK(load(folder.path, q, &error));
    const auto loaded = Clock::now();
    const uint64_t h = code_hash(q);
    const auto hashed = Clock::now();
    const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    std::printf("  saved in %.0f ms, loaded in %.0f ms; the hash of 16 MiB took %.0f ms\n", ms(start, saved), ms(saved, loaded), ms(loaded, hashed));
    CHECK(ms(saved, loaded) < 1000);
    CHECK(h == code_hash(p) && q.functions.size() == p.functions.size() && q.pointers.size() == p.pointers.size());
    CHECK(q.functions.back().name == p.functions.back().name && q.functions[5].address == p.functions[5].address && q.functions[6].guess == p.functions[6].guess);
    CHECK(q.pointers.back().target == p.pointers.back().target && q.segments[0].bytes == p.segments[0].bytes);
}

TEST_CASE(stops) {
    const StopHandler before = set_stop_handler([](const char* text) { throw std::runtime_error(text); });
    std::string said, longer;
    try { stop("arm: %d and %s", 7, "a word"); } catch (const std::runtime_error& e) { said = e.what(); }
    const std::string many(5000, 'x');                                      // a backtrace is long, and no part of it is lost
    try { stop("arm: %s!\n", many.c_str()); } catch (const std::runtime_error& e) { longer = e.what(); }
    set_stop_handler(before);
    CHECK_STR(said.c_str(), "arm: 7 and a word");
    CHECK(longer == "arm: " + many + "!");
    CHECK(first_time("nue_test") && !first_time("nue_test") && first_time("nue_test", 1));
}

TEST_MAIN_BEGIN
RUN(round_trip);
RUN(names);
RUN(damaged);
RUN(hash);
RUN(large);
RUN(stops);
TEST_MAIN_END
