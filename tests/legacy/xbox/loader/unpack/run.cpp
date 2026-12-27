// nue_xbox_unpack from the outside: a title in a disc image is found and unpacked, then the same image is mounted as "disc:" and the title read from there.
#include "disc_builder.hpp"
#include "engine.hpp"
#include "legacy/xbox/xbe_builder.hpp"
#include "nue_legacy/xbox/loader/disc_provider.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"

#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <utility>
#if !defined(_WIN32)
#include <sys/wait.h>
#endif

using namespace nue::legacy::xbox::loader;
using namespace xbox_test;
namespace x86 = nue::legacy::x86;

namespace {
std::string tool;

std::vector<uint8_t> title(const std::u16string& name, uint32_t id, std::vector<uint8_t> code) {
    XbeBuilder x;
    x.title = name;
    x.title_id = id;
    x.section(".text", 0x11000, std::move(code), kCode);
    std::vector<uint8_t> data(0x40);
    put32(&data[0], 0x80000008);
    put32(&data[4], 0x80000031);
    x.section(".rdata", 0x12000, data, kPreload);
    x.section("$$XTIMAGE", 0x13000, pattern(99, 1), 8);
    x.entry = 0x11000;
    x.imports = 0x12000;
    x.libraries = {{"XAPILIB", 1, 0, 5849, 1}};
    x.debug_path = "d:\\work\\title.exe";
    return x.build();
}
const std::vector<uint8_t> kLauncher = title(u"Launcher", 0x4E550001, {0x90, 0xC3}), kGame = title(u"The game", 0x4E550002, {0x33, 0xC0, 0xC3});

std::vector<uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    const std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return {s.begin(), s.end()};
}

struct Result { int code; std::string said; bool says(const std::string& text) const { return said.find(text) != std::string::npos; } };
Result run(const Folder& folder, const std::vector<std::string>& arguments) {
    const auto quoted = [](const std::string& s) { return "\"" + s + "\""; };
    std::string command = quoted(tool);
    for (const std::string& a : arguments) command += " " + quoted(a);
    command += " > " + quoted((folder.path / "said.txt").make_preferred().string()) + " 2>&1";
#if defined(_WIN32)
    const int code = std::system(quoted(command).c_str());                              // cmd takes the outer quotes away
#else
    const int status = std::system(command.c_str());
    const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
    const std::vector<uint8_t> said = read_file(folder.path / "said.txt");
    Result r{code, {said.begin(), said.end()}};
    std::printf("  exit %d\n%s", r.code, r.said.c_str());
    return r;
}
// The program folder holds what the loader makes of the file, under this name.
bool program_is(const Folder& folder, const std::string& where, const std::vector<uint8_t>& file, const std::string& name) {
    x86::Program p;
    std::string error;
    Xbe x;
    if (!x86::load(folder.path / where, p, &error)) { std::printf("  %s\n", error.c_str()); return false; }
    return parse(file, x) && p.name == name && p.entry == x.entry && p.sections.size() == x.sections.size() + 1 && p.imports.size() == 2 && x86::code_hash(p) == x86::code_hash(to_program(file, x, name));
}

DiscBuilder disc() {
    DiscBuilder d;
    d.file("default.xbe", kLauncher);
    d.file("media/game.xbe", kGame);
    d.file("media/intro.xmv", pattern(3'000'001, 5));                                  // more than the tool writes at once
    d.file("media/empty.bin", {});
    d.folder("saves");
    return d;
}
}  // namespace

TEST_CASE(several_programs) {
    Folder folder("nue xbox unpack");
    folder.write("title.iso", disc().build());
    Result r = run(folder, {folder.file("title.iso"), folder.file("programs")});
    CHECK_EQ(r.code, 0);
    CHECK(r.says("Launcher (4E550001") && r.says("The game (4E550002") && r.says("library XAPILIB 1.0.5849") && r.says("built as d:\\work\\title.exe") && r.says("title image of 99 bytes"));
    CHECK(program_is(folder, "programs/default", kLauncher, "default"));
    CHECK(program_is(folder, "programs/game", kGame, "game"));
    CHECK(!std::filesystem::exists(folder.path / "programs/program.txt"));

    CHECK_EQ(run(folder, {folder.file("title.iso"), folder.file("named"), "mine"}).code, 0);
    CHECK(program_is(folder, "named/mine_default", kLauncher, "mine_default") && program_is(folder, "named/mine_game", kGame, "mine_game"));

    CHECK_EQ(run(folder, {folder.file("title.iso"), folder.file("one"), "--only", "MEDIA\\game.xbe"}).code, 0);
    CHECK(program_is(folder, "one", kGame, "game"));
    CHECK_EQ(run(folder, {"--only", "default.xbe", folder.file("title.iso"), folder.file("first"), "first"}).code, 0);
    CHECK(program_is(folder, "first", kLauncher, "first"));
    r = run(folder, {folder.file("title.iso"), folder.file("none"), "--only", "other.xbe"});
    CHECK(r.code == 1 && r.says("no executable other.xbe"));
}

TEST_CASE(one_program) {
    Folder folder("nue xbox unpack");
    DiscBuilder d;
    d.file("default.xbe", kGame);
    d.file("data.bin", pattern(10, 1));
    folder.write("title.iso", d.build());
    CHECK_EQ(run(folder, {folder.file("title.iso"), folder.file("program")}).code, 0);
    CHECK(program_is(folder, "program", kGame, "game"));
    CHECK_EQ(run(folder, {folder.file("title.iso"), folder.file("other"), "other"}).code, 0);
    CHECK(program_is(folder, "other", kGame, "other"));

#if !defined(_WIN32)                                                                    // there the 400 MB before the partition would be written, here they are a hole
    folder.write("whole.iso", {});
    std::filesystem::resize_file(folder.path / "whole.iso", kTitlePartition);
    const std::vector<uint8_t> partition = d.build();
    std::ofstream out(folder.path / "whole.iso", std::ios::binary | std::ios::app);
    out.write(reinterpret_cast<const char*>(partition.data()), std::streamsize(partition.size()));
    out.close();
    const Result r = run(folder, {"--list", folder.file("whole.iso")});
    CHECK(r.code == 0 && r.says("the title's partition begins at 18300000"));
    CHECK_EQ(run(folder, {folder.file("whole.iso"), folder.file("whole")}).code, 0);
    CHECK(program_is(folder, "whole", kGame, "game"));
#endif

    folder.write("default.xbe", kLauncher);                                            // without a disc around it
    CHECK_EQ(run(folder, {folder.file("default.xbe"), folder.file("bare")}).code, 0);
    CHECK(program_is(folder, "bare", kLauncher, "game"));
}

TEST_CASE(files) {
    Folder folder("nue xbox unpack");
    folder.write("title.iso", disc().build());
    Result r = run(folder, {"--list", folder.file("title.iso")});
    CHECK_EQ(r.code, 0);
    CHECK(r.says("  media/\n") || r.says("  media/\r\n"));
    CHECK(r.says("   3000001  media/intro.xmv") && r.says(std::to_string(kGame.size()) + "  media/game.xbe") && r.says("  saves/") && r.says("6 files and folders"));
    r = run(folder, {"--extract", folder.file("title.iso"), folder.file("files")});
    CHECK(r.code == 0 && r.says("4 files"));
    CHECK(read_file(folder.path / "files/default.xbe") == kLauncher && read_file(folder.path / "files/media/game.xbe") == kGame && read_file(folder.path / "files/media/intro.xmv") == pattern(3'000'001, 5));
    CHECK(std::filesystem::is_directory(folder.path / "files/saves") && std::filesystem::exists(folder.path / "files/media/empty.bin") && std::filesystem::file_size(folder.path / "files/media/empty.bin") == 0);
}

TEST_CASE(faults) {
    Folder folder("nue xbox unpack");
    CHECK_EQ(run(folder, {}).code, 2);
    CHECK_EQ(run(folder, {"--list"}).code, 2);
    CHECK_EQ(run(folder, {"--what", "a", "b"}).code, 2);
    Result r = run(folder, {folder.file("missing.iso"), folder.file("out")});
    CHECK(r.code == 1 && r.says("cannot read"));
    folder.write("text.iso", std::vector<uint8_t>(100'000, 'x'));
    r = run(folder, {folder.file("text.iso"), folder.file("out")});
    CHECK(r.code == 1 && r.says("neither an executable of the Xbox nor a disc image"));

    DiscBuilder d;
    d.file("readme.txt", pattern(10, 1));
    folder.write("empty.iso", d.build());
    r = run(folder, {folder.file("empty.iso"), folder.file("out")});
    CHECK(r.code == 1 && r.says("no executable (*.xbe) on the disc"));

    std::vector<uint8_t> damaged = kGame;                                              // one that is damaged does not keep the others from being unpacked, and is not kept quiet
    put32(&damaged[0x104], 0x400000);
    d.file("bad.xbe", damaged);
    d.file("default.xbe", kLauncher);
    folder.write("half.iso", d.build());
    r = run(folder, {folder.file("half.iso"), folder.file("half")});
    CHECK(r.code == 1 && r.says("ERROR: bad.xbe: XBE: its base address"));
    CHECK(program_is(folder, "half/default", kLauncher, "default") && !std::filesystem::exists(folder.path / "half/bad"));
}

// The other end of the way: the running game reads the executable the code was made from, and everything else, from the image.
TEST_CASE(the_same_image_in_the_game) {
    Engine engine;
    const Folder& folder = engine.folder;
    folder.write("title.iso", disc().build());
    CHECK_EQ(run(folder, {folder.file("title.iso"), folder.file("programs")}).code, 0);
    std::string error;
    CHECK_EQ(mount_image("disc", folder.file("title.iso"), &error), NUE_OK);
    CHECK_STR(error.c_str(), "");
    const std::vector<std::pair<std::string, std::string>> programs = {{"default.xbe", "default"}, {"MEDIA\\GAME.XBE", "game"}};
    for (const auto& [path, name] : programs) {
        const std::vector<uint8_t> file = load("disc:" + path);
        std::vector<uint8_t> memory(0x20000);
        const Target target{memory.data(), [](uint32_t, uint32_t) { return true; }, [](uint32_t ordinal) { return 0xB0000000 + ordinal; }};
        Image image;
        CHECK(Image::load(file, target, image, &error));
        x86::Program p;
        CHECK(x86::load(folder.path / "programs" / name, p, &error));
        CHECK_EQ(image.code_hash(), x86::code_hash(p));                                 // what the bridge asks before it runs the code
        CHECK_EQ(memory[0x12000], 8);
    }
    CHECK(load("disc:media/intro.xmv") == pattern(3'000'001, 5));
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    tool = argv[1];
#if defined(_WIN32)
    for (char& c : tool) if (c == '/') c = '\\';                                        // cmd starts nothing with other separators
#endif
    RUN(several_programs);
    RUN(one_program);
    RUN(files);
    RUN(faults);
    RUN(the_same_image_in_the_game);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
