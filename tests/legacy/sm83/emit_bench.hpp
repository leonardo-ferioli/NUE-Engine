// A program and its analysis, written by hand, for the tests of the emitter by itself: what a plain walk finds from the places that a test names.
#pragma once

#include "asm/assembler.hpp"
#include "emit_walk.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace nue::legacy::sm83::test {

// A folder that goes away with the test.
struct Folder {
    std::filesystem::path path;
    explicit Folder(const char* name) : path(std::filesystem::temp_directory_path() / (std::string("nue_sm83_") + name + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) { std::filesystem::create_directories(path); }
    ~Folder() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    std::string at(const std::string& name) const { return (path / name).generic_string(); }
    void write(const std::string& name, const std::string& text) const { std::ofstream(path / name, std::ios::binary) << text; }
    bool has(const std::string& name) const { return std::filesystem::exists(path / name); }
    std::string read(const std::string& name) const {
        std::ifstream f(path / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
};

struct Bench {
    recomp::Config config;
    recomp::Analysis analysis;
    recomp::Problems problems;

    explicit Bench(const std::string& source, unsigned banks = 4) { config.name = "bench"; config.rom = make_rom(source, banks); }
    void code(recomp::Location where, const std::string& name = "") {
        if (!name.empty()) analysis.names[where] = name;
        walk(config, analysis, {{where, recomp::Found::configured}});
    }
};

inline unsigned count(const std::string& text, const std::string& part) {
    unsigned n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}
inline bool holds(const std::string& text, const std::string& part) {
    if (count(text, part)) return true;
    std::printf("---- not there: %s\n%s----\n", part.c_str(), text.c_str());
    return false;
}

}  // namespace nue::legacy::sm83::test
