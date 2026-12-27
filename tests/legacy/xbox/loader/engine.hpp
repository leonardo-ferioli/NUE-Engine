// NUE without a window or a sound, with a folder of its own for the files of a test: what a host program has around a title.
#pragma once
#include "nue/nue.h"
#include "nue_test.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace xbox_test {

struct Folder {
    std::filesystem::path path;
    explicit Folder(const std::string& name) {
        path = std::filesystem::temp_directory_path() / (name + " " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));      // a space: paths have them
        std::filesystem::create_directories(path);
    }
    ~Folder() { std::error_code code; std::filesystem::remove_all(path, code); }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;

    std::string file(const std::string& name) const { return (path / name).generic_string(); }
    void write(const std::string& name, const std::vector<uint8_t>& bytes) const {
        std::filesystem::create_directories((path / name).parent_path());
        std::ofstream out(path / name, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        out.close();
        CHECK(bool(out));
    }
};

struct Engine {
    Folder folder{"nue xbox loader"};
    Engine() {
        const std::string data = folder.file("data"), user = folder.file("user");
        std::filesystem::create_directories(data);
        nue_init_desc d;
        NUE_STRUCT_INIT(&d);
        d.api_version = NUE_API_VERSION;
        d.app_name = "NUE test";
        d.app_id = "nue-test";
        d.org_name = "NUE";
        d.backend = NUE_BACKEND_NULL;
        d.flags = NUE_INIT_HEADLESS | NUE_INIT_NO_CRASH_HANDLER | NUE_INIT_DETERMINISTIC | NUE_INIT_NO_LOG_FILE;
        d.game_data_path = data.c_str();
        d.user_data_path = user.c_str();
        d.log_level = NUE_LOG_WARN;
        CHECK_EQ(nue_init(&d), NUE_OK);
    }
    ~Engine() { nue_shutdown(); }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
};

inline std::vector<uint8_t> load(const std::string& path) {
    void* data = nullptr;
    size_t size = 0;
    if (NUE_FAILED(nue_file_load(path.c_str(), &data, &size))) return {};
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    std::vector<uint8_t> v(bytes, bytes + size);
    nue_free(data);
    return v;
}

}  // namespace xbox_test
