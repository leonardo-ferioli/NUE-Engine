// Runs every subject twice, recompiled from ARM code and compiled for this machine, and compares what they say.
//
//   run <library.so> [<subject>...]           exit code 0: every text is the same
#include "a64/compiled/imports.hpp"
#include "a64/compiled/process.hpp"
#include "a64/compiled/subjects/subject.hpp"
#include "subjects.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#define SUBJECT_NAME(name) SUBJECT(name);
#include "a64/compiled/subjects/list.inc"
#undef SUBJECT_NAME

namespace {

struct Subject { const char* name; void (*here)(); };
const Subject kSubjects[] = {
#define SUBJECT_NAME(name) {#name, &subject_##name},
#include "a64/compiled/subjects/list.inc"
#undef SUBJECT_NAME
};

// The lines of which there are two, at most 12 of them.
void show_difference(const std::string& here, const std::string& there) {
    size_t a = 0, b = 0;
    uint32_t line = 1, shown = 0;
    while ((a < here.size() || b < there.size()) && shown < 12) {
        const size_t a_end = std::min(here.find('\n', a), here.size()), b_end = std::min(there.find('\n', b), there.size());
        const std::string expected = a < here.size() ? here.substr(a, a_end - a) : "(nothing)", got = b < there.size() ? there.substr(b, b_end - b) : "(nothing)";
        if (expected != got) std::printf("    line %u: %s\n         here: %s\n", line, got.c_str(), expected.c_str()), ++shown;
        a = std::min(a_end + 1, here.size() + 1);
        b = std::min(b_end + 1, there.size() + 1);
        ++line;
    }
}

int run(const char* path, const char* const* wanted, int count) {
    a64_compiled::Library library;
    std::string error;
    if (!a64_compiled::read_library(path, library, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    a64_compiled::Process process(library, subjects_module, a64_compiled::imports());
    if (const std::string why = process.construct(); !why.empty()) return std::printf("the constructors: %s\n", why.c_str()), 1;
    std::printf("%zu segments, %zu imports, %zu relocations, %zu constructors, %zu bytes of thread-local variables\n", library.program.segments.size(), library.program.imports.size(),
                library.relocations.size(), library.constructors.size(), size_t(library.threads.size));
    uint32_t wrong = 0, lines = 0;
    for (const Subject& s : kSubjects) {
        if (count && std::none_of(wanted, wanted + count, [&](const char* w) { return !std::strcmp(w, s.name); })) continue;
        a64_compiled::said();
        s.here();
        const std::string here = a64_compiled::said();
        const auto begin = std::chrono::steady_clock::now();
        const std::string why = process.call(std::string("subject_") + s.name);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
        const std::string there = a64_compiled::said();
        const uint32_t all = uint32_t(std::count(here.begin(), here.end(), '\n'));
        const bool good = why.empty() && here == there && all;
        std::printf("%-18s %3u lines, %7.1f ms: %s\n", s.name, all, ms, good ? "the same" : "DIFFERENT");
        lines += all;
        if (good) continue;
        ++wrong;
        if (!why.empty()) std::printf("    stopped: %s\n", why.c_str());
        show_difference(here, there);
    }
    std::printf("%u lines compared, %u subjects wrong\n", lines, wrong);
    return wrong != 0 || !lines;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try {
        return run(argv[1], argv + 2, argc - 2);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
