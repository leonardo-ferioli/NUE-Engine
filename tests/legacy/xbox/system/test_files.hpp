// For the tests of files and drives: a console with a disc and a hard disk in a temporary folder, and the calls of a title written shorter. The routines of a test run as threads of the
// title, because files wait, and every call goes through the export table.
#pragma once
#include "io/files.hpp"
#include "legacy/xbox/loader/engine.hpp"
#include "test_threads.hpp"

namespace files_test {
using namespace threads_test;
using namespace nue::legacy::xbox::system::io;

inline constexpr uint32_t kDos = 0xFFFFFFFD;                                        // the root of drive letters
inline constexpr uint32_t kSync = kSynchronousNonalert;
inline constexpr uint32_t kToRead = kGenericRead | kSynchronize, kToWrite = kGenericWrite | kSynchronize, kToBoth = kToRead | kToWrite, kToDelete = kDelete | kSynchronize;

inline SystemConfig on_disk() {
    SystemConfig config;
    config.hard_disk = "user:xbox/";
    return config;
}
struct Stage {
    xbox_test::Engine engine;
    Running console{on_disk()};
    explicit Stage(SystemConfig config = on_disk()) : console(std::move(config)) {}
    void disc_file(const std::string& name, std::string_view text) { engine.folder.write("data/" + name, {text.begin(), text.end()}); }
};
inline Stage* t_stage = nullptr;                                                    // for a routine that puts files on the host itself

// Runs a routine as the title's first thread. The disc has two files.
template <auto Function> int with_drives(SystemConfig config = on_disk()) {
    t_trace.clear();
    Stage stage(std::move(config));
    t_stage = &stage;
    stage.disc_file("default.xbe", "the executable");
    stage.disc_file("Media/Level1.bin", "0123456789abcdefghijklmnopqrstuvwxyz");
    const int code = stage.console.run<Function>();
    t_stage = nullptr;
    return code;
}

struct Title {
    explicit Title(X86Context& context) : ctx(context) {}
    X86Context& ctx;
    uint32_t block = c().memory(sizeof(IoStatusBlock)), out = c().memory(16), buffer = c().memory(4096);
    NtStatus status = 0;                                                            // of the last call
    uint32_t information = 0;                                                       // and what it left in the status block; ~0: nothing

    NtStatus call(std::string_view name, std::initializer_list<uint32_t> arguments) {
        *k().ptr<IoStatusBlock>(block) = {NtStatus(0xDEAD), ~0u};
        status = NtStatus(c().call(ctx, name, arguments));
        information = k().ptr<IoStatusBlock>(block)->Information;
        if (status == kStatusSuccess && information != ~0u) CHECK_EQ(k().ptr<IoStatusBlock>(block)->Status, kStatusSuccess);
        return status;
    }
    uint32_t attributes(std::string_view name, uint32_t root = kDos) {              // names that begin with '\' have no root
        const uint32_t at = c().memory(sizeof(ObjectAttributes));
        *k().ptr<ObjectAttributes>(at) = {!name.empty() && name[0] == '\\' ? 0 : root, c().ansi(name), 0x40};
        return at;
    }
    uint32_t number(int64_t value) {
        const uint32_t at = c().memory(8);
        *k().ptr<int64_t>(at) = value;
        return at;
    }
    // NtCreateFile. The handle, or 0.
    uint32_t create(std::string_view name, uint32_t access, uint32_t disposition, uint32_t options = kSync, uint32_t share = kShareRead, uint32_t kind = 0, uint32_t root = kDos, int64_t room = 0) {
        c().word(out) = 0;
        call("NtCreateFile", {out, access, attributes(name, root), block, room ? number(room) : 0, kind, share, disposition, options});
        return c().word(out);
    }
    uint32_t open(std::string_view name, uint32_t access = kToRead, uint32_t options = kSync, uint32_t share = kShareAll) {
        c().word(out) = 0;
        call("NtOpenFile", {out, access, attributes(name), block, share, options});
        return c().word(out);
    }
    void letter(std::string_view name, std::string_view target) {                   // of a drive, as the SDK's start code makes them
        CHECK_EQ(call("IoCreateSymbolicLink", {c().ansi("\\??\\" + std::string(name)), c().ansi(target)}), kStatusSuccess);
    }
    void close(uint32_t handle) { CHECK_EQ(NtStatus(c().call(ctx, "NtClose", {handle})), kStatusSuccess); }
    NtStatus read(uint32_t file, uint32_t bytes, int64_t offset = -2) { return call("NtReadFile", {file, 0, 0, 0, block, buffer, bytes, offset == -2 ? 0 : number(offset)}); }
    NtStatus write(uint32_t file, std::string_view text, int64_t offset = -2) {
        const uint32_t from = text.size() <= 4096 ? buffer : c().memory(uint32_t(text.size()));
        if (!text.empty()) std::memcpy(k().ptr<char>(from), text.data(), text.size());
        return call("NtWriteFile", {file, 0, 0, 0, block, from, uint32_t(text.size()), offset == -2 ? 0 : number(offset)});
    }
    std::string text(uint32_t bytes) { return {k().ptr<char>(buffer), bytes}; }     // what was read
    std::string contents(std::string_view name) {
        const uint32_t file = open(name);
        CHECK(file != 0);
        std::string all;
        while (file && read(file, 4096) == kStatusSuccess) all += text(information);
        if (file) close(file);
        return all;
    }
    // A file of that name with that text, closed again.
    void put(std::string_view name, std::string_view text) {
        const uint32_t file = create(name, kToWrite, kOverwriteIf);
        CHECK(file && write(file, text) == kStatusSuccess);
        if (file) close(file);
    }
    template <class T> T query(uint32_t file, uint32_t what) {
        std::memset(k().ptr<uint8_t>(buffer), 0, sizeof(T));
        CHECK_EQ(call("NtQueryInformationFile", {file, block, buffer, uint32_t(sizeof(T)), what}), kStatusSuccess);
        return *k().ptr<T>(buffer);
    }
    template <class T> NtStatus set(uint32_t file, uint32_t what, const T& value) {
        std::memcpy(k().ptr<uint8_t>(buffer), &value, sizeof(T));
        return call("NtSetInformationFile", {file, block, buffer, uint32_t(sizeof(T)), what});
    }
    template <class T> T volume(uint32_t file, uint32_t what) {
        CHECK_EQ(call("NtQueryVolumeInformationFile", {file, block, buffer, uint32_t(sizeof(T)), what}), kStatusSuccess);
        return *k().ptr<T>(buffer);
    }
};

}  // namespace files_test
