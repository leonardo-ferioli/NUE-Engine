// The loader on the test programs (title/): layout, relocations, imports, exports, thread-local storage, unwind table, and files that are damaged.
#include "guest.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/loader.hpp"
#include "nue_legacy/xone/system.hpp"
#include "loader/modules.hpp"
#include "nue_test.h"

#include <fstream>
#include <iterator>
#include <random>
using namespace nue::legacy::xone;

static std::vector<uint8_t> read_file(const std::string& name) {
    const char* moved = std::getenv("NUE_XONE_TITLE_DIR");     // run_arm64.py
    std::ifstream f(std::string(moved ? moved : NUE_XONE_TITLE_DIR) + "/console/" + name, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
template <class T> static T at(uint64_t address) { T v; std::memcpy(&v, reinterpret_cast<const void*>(address), sizeof v); return v; }

static const Image *g_helper, *g_title;
TEST_CASE(library) {
    const auto file = read_file("helper.dll");
    std::string error;
    uint64_t variable = 0;
    ImageOptions options;
    options.name = "helper.dll";
    options.image_variable = &variable;
    g_helper = load_image(file.data(), file.size(), options, &error);
    CHECK_STR(error.c_str(), "");
    CHECK(g_helper && g_helper->library && variable == g_helper->base && !(variable & 0xFFFF));
    const uint64_t module = find_module("HELPER");
    CHECK_EQ(module, variable);
    CHECK_EQ(find_module("C:\\folder\\helper.dll"), variable);
    CHECK_EQ(module_export(module, nullptr, 77), module_export(module, "helper_ordinal_by_name", 0));
    CHECK(module_export(module, "helper_name", 0) != 0);
    CHECK_EQ(module_export(module, "helper_forwarded", 0), module_export(module, "helper_name", 0));
    CHECK_EQ(module_export(module, "helper", 0), 0u);
    CHECK_EQ(module_export(module, "zzz", 0), 0u);
    CHECK_EQ(module_export(module, nullptr, 5), 0u);
    const uint64_t data = module_export(module, "helper_data", 0);
    CHECK_EQ(at<uint32_t>(data + 12), 44u);
    // Every pointer in the image points into it: look for the table of names.
    bool found = false;
    for (uint64_t p = module + 0x1000; p + 32 < module + g_helper->size; p += 8) {
        const uint64_t a = at<uint64_t>(p), b = at<uint64_t>(p + 8);
        if (a - module < g_helper->size - 8 && b - module < g_helper->size - 8 && !std::strcmp(reinterpret_cast<const char*>(a), "zero") && !std::strcmp(reinterpret_cast<const char*>(b), "one")) found = true;
    }
    CHECK(found);
}

TEST_CASE(program) {
    const auto file = read_file("title.exe");
    std::string error;
    ImageOptions options;
    options.name = "title.exe";
    g_title = load_image(file.data(), file.size(), options, &error);
    CHECK_STR(error.c_str(), "");
    CHECK(g_title && !g_title->library);
    if (!g_title) return;
    CHECK_EQ(g_title->stack_reserve, 0x200000u);
    CHECK_EQ(g_title->tls_callbacks.size(), 1u);
    CHECK_EQ(g_title->tls_index, 0u);
    CHECK_EQ(main_module(), g_title->base);
    CHECK(image_of(g_title->entry) == g_title && image_of(1) == nullptr);
    CHECK(g_title->unwind_count > 0);
    for (uint32_t i = 0; i < g_title->unwind_count; ++i) {
        const RuntimeFunction& f = g_title->unwind[i];
        const Image* owner = nullptr;
        CHECK(find_runtime_function(g_title->base + f.begin, &owner) == &f && owner == g_title);
        CHECK(find_runtime_function(g_title->base + f.end - 1) == &f);
    }
    CHECK(find_runtime_function(g_title->base + 0x10) == nullptr);
}

TEST_CASE(missing_import) {                                 // loads; says what is missing only when it is called
    const auto file = read_file("missing.exe");
    std::string error;
    ImageOptions options;
    options.name = "missing.exe";
    CHECK(load_image(file.data(), file.size(), options, &error) != nullptr);
    CHECK_STR(error.c_str(), "");
    const uint64_t stub = resolve_import("absent.dll", "not_there", 0);
    CHECK_EQ(stub, resolve_import("ABSENT.DLL", "not_there", 0));
    CHECK_STR(bridge::name_of(stub), "absent.dll!not_there");
    CHECK_STR(bridge::name_of(resolve_import("absent.dll", nullptr, 9)), "absent.dll!#9");
    override_import("absent.dll", "not_there", 0x1234);
    CHECK_EQ(resolve_import("absent.dll", "not_there", 0), 0x1234u);
}

TEST_CASE(damaged) {
    std::string error;
    CHECK(load_image("MZ", 2, {}, &error) == nullptr && !error.empty());
    const auto good = read_file("helper.dll");              // without thread-local storage: a bad one leaves nothing behind
    for (size_t cut : {0u, 1u, 63u, 64u, 200u, 400u, 1000u, 2000u}) CHECK(load_image(good.data(), std::min(cut, good.size()), {}, &error) == nullptr);
    std::mt19937 random(7);
    int loaded = 0;
    for (int i = 0; i < 3000; ++i) {
        auto file = good;
        for (int k = 1 + random() % 4; k; --k) {
            const size_t where = random() % 3 ? random() % 1024 : random() % file.size();
            file[where] = uint8_t(random() % 4 ? random() : 0xFF);
        }
        ImageOptions options;
        options.name = "damaged.dll";
        const Image* image = load_image(file.data(), file.size(), options, &error);
        if (image) { ++loaded; module_export(image->base, "helper_name", 0); module_export(image->base, nullptr, 77); find_runtime_function(image->base + 0x1040); }
    }
    std::printf("  3000 damaged files, %d still loaded\n", loaded);
}

TEST_MAIN_BEGIN
    RUN(library);
    RUN(program);
    RUN(missing_import);
    RUN(damaged);
TEST_MAIN_END
