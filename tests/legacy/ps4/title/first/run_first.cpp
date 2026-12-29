// The host program of the test: loads the files that make_first.cpp wrote with the functions that the recompiler made of them, starts the title over the system
// layer, and compares the table it left in its memory with the same sums in C++. Without the helper the title has to stop at the call, and say what is missing.
//
//   run_first <folder> [without-helper [names]]        names: the port has a list of the real names of functions
#include "eboot.h"
#include "helper.h"

#include "results.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/host_program.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"
#include "nue_legacy/ps4/system/system.hpp"
#include "nue_test.h"

#include "nue/core.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

NUE_PS4_HOST_PROGRAM()

namespace x64 = nue::legacy::x64;
using namespace nue::legacy::ps4;
using namespace first_title;

static std::string g_folder;
static bool says(const std::string& text, const std::string& words) {
    if (text.find(words) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", text.c_str(), words.c_str());
    return false;
}

static const Module* load(const char* name, const X64Module& code) {
    std::ifstream f(g_folder + "/" + name, std::ios::binary);
    const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::string path = std::string("/app0/") + name;
    std::string error;
    const Module* m = load_module(file.data(), file.size(), {path.c_str(), &code}, &error);
    CHECK(m != nullptr);
    CHECK_STR(error.c_str(), "");
    return m;
}

static Results results_of(const Module& program) {
    Results r{};
    const uint64_t at = find_symbol(program, nid_of("results"));
    CHECK(at != 0 && module_at(at) == &program);
    if (at) std::memcpy(&r, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), sizeof r);
    return r;
}
static bool untouched(const void* part, size_t bytes) {
    for (size_t i = 0; i < bytes; ++i) if (static_cast<const uint8_t*>(part)[i] != kUntouched) return false;
    return true;
}

// __tls_get_addr is the layer's (src/legacy/ps4/system/threads). Until it is written there the test brings it.
static uint64_t thread_variable(const uint64_t* index) { return reinterpret_cast<uint64_t>(tls_address(static_cast<uint32_t>(index[0]), index[1])); }
static const Export kThreads[] = {NUE_PS4_EXPORT_AS("__tls_get_addr", thread_variable, Done, "")};
static void add_layer() {
    add_system();
    const Export* e = find_export("libkernel", nid_of("__tls_get_addr"));
    if (!e || !e->address) add_library("libkernel", "libkernel", kThreads, std::size(kThreads));
}

// The helper's function once more.
struct HelperThread { uint32_t calls = kHelperCalls; uint64_t large = kHelperLarge; };
static uint64_t helper_sum(HelperThread& t, uint64_t a, uint64_t b) { return a + 3 * b + t.calls++ + t.large + kHelperStarted; }

TEST_CASE(whole) {
    add_layer();
    const Module* helper = load("helper.prx", helper_module);
    const Module* program = load("eboot.bin", eboot_module);
    if (!helper || !program) return;
    std::string error;
    CHECK(link_modules(&error));
    CHECK_STR(error.c_str(), "");
    CHECK(program->program && !helper->program && helper->needed);
    CHECK(program->tls_module == 1 && helper->tls_module == 2);
    Results r = results_of(*program);
    CHECK(untouched(&r, sizeof r));

    TitleOptions options;
    options.arguments = {"one", "two"};
    const uint64_t earlier = services().process_time_us();
    CHECK(start_title(options));
    int code = 0;
    const bool ended = wait_title(100'000, &code);
    CHECK(ended);
    if (!ended) return;
    const uint64_t later = services().process_time_us();

    r = results_of(*program);
    CHECK_EQ(r.arguments, 1 + options.arguments.size());
    CHECK_EQ(r.first_character, uint32_t('/'));
    HelperThread t;
    CHECK_EQ(r.sums[0], helper_sum(t, kAddend, '/'));
    CHECK_EQ(r.sums[1], helper_sum(t, kAddend, '/'));
    CHECK_EQ(r.own, kOwn + kOwnAdded);
    CHECK_EQ(r.zero, 0u);
    CHECK_EQ(r.pointed, 3 * kScaled + 1);
    CHECK_EQ(r.slept, 0);
    CHECK(earlier <= r.before && r.before + kSleep <= r.after && r.after <= later);
    CHECK_EQ(r.clock, kernel_error(kEINVAL));
    CHECK_EQ(r.code, ((static_cast<uint32_t>(r.sums[0]) + static_cast<uint32_t>(r.sums[1])) ^ (kOwn + kOwnAdded)) + 3 * kScaled + 1 - 0x80020016u);
    CHECK_EQ(code, static_cast<int32_t>(r.code));
    CHECK(untouched(&r.unused, sizeof r.unused));

    // what the title wrote into its thread-local variables is gone with its thread: this one has its own
    CHECK_EQ(*static_cast<const uint32_t*>(tls_address(helper->tls_module, 0)), kHelperCalls);
    CHECK_EQ(*static_cast<const uint32_t*>(tls_address(program->tls_module, 0)), kOwn);
    CHECK(!helper->started);                                              // it has ended with the title
}

static const Nid kHelperSum = nid_of("helper_sum");
static const char* name_of(const char* nid) { return std::string_view(nid) == std::string_view(kHelperSum) ? "helper_sum" : nullptr; }
static bool g_names = false;
static std::string g_stopped, g_warned;                                   // read when the threads that write them are done
static void NUE_CALL keep_warning(void*, const nue_log_record* record) { if (std::strstr(record->message, "helper.prx")) g_warned = record->message; }

TEST_CASE(without_helper) {
    if (g_names) set_nid_names(&name_of);
    add_layer();
    const Module* program = load("eboot.bin", eboot_module);
    if (!program) return;

    // a program without one of its modules can be linked: the log names the file
    nue_log_sink_desc sink{};
    sink.struct_size = sizeof sink;
    sink.kind = NUE_LOG_SINK_CALLBACK;
    sink.min_level = NUE_LOG_WARN;
    sink.callback = &keep_warning;
    nue_log_sink_id id = 0;
    CHECK_EQ(nue_log_add_sink(&sink, &id), NUE_OK);
    std::string error;
    CHECK(link_modules(&error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(nue_log_remove_sink(id), NUE_OK);
    CHECK(says(g_warned, "/app0/eboot.bin needs helper.prx"));

    // and it runs up to the call
    x64::set_fatal_handler([](const char* text) { g_stopped = text; exit_thread(0); });
    CHECK(start_title({}));
    int code = -1;
    const bool ended = wait_title(100'000, &code);
    CHECK(ended);
    if (!ended) return;
    x64::set_fatal_handler(nullptr);
    CHECK_EQ(code, 0);                                                    // its last thread has ended
    char place[64];
    const uint64_t back = find_symbol(*program, nid_of("after_the_call"));
    std::snprintf(place, sizeof place, "called from eboot.bin+%llx)", static_cast<unsigned long long>(back - program->base));
    CHECK(says(g_stopped, std::string("helper!") + (g_names ? "helper_sum" : kHelperSum.text) + " is not implemented"));
    CHECK(says(g_stopped, place));
    const Results r = results_of(*program);
    CHECK_EQ(r.arguments, 1u);
    CHECK_EQ(r.first_character, uint32_t('/'));
    CHECK(untouched(r.sums, sizeof r.sums) && untouched(&r.own, sizeof r.own) && untouched(&r.code, sizeof r.code));
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set_terminate(nue_test::on_terminate);
    if (argc < 2) return 2;
    g_folder = argv[1];
    g_names = argc > 3;
    if (argc > 2) RUN(without_helper);
    else RUN(whole);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
