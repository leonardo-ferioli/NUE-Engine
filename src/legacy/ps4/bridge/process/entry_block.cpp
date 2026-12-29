// What the console's kernel leaves on the stack of a program's first thread, as FreeBSD does: argc, argv, 0, environment, 0, pairs of auxiliary values up to the pair 0.
#include "images.hpp"

#include <random>

namespace nue::legacy::ps4::process {
namespace {

enum Auxiliary : uint64_t {
    kEnd = 0, kProgramHeaders = 3, kProgramHeaderBytes = 4, kProgramHeaderCount = 5, kPageBytes = 6, kBase = 7, kFlags = 8, kEntry = 9, kProgramPath = 15,
    kCanary = 16, kCanaryBytes = 17, kSystemRelease = 18, kProcessors = 19, kPageSizes = 20, kPageSizesBytes = 21, kStackProtection = 23,
};
constexpr uint64_t kCanarySize = 64;

}  // namespace

uint64_t entry_block_bytes(const Module& program, const std::vector<std::string>& arguments) {
    uint64_t bytes = 1024 + program.path.size() + 1;                    // the fixed part is some 500
    for (const std::string& a : arguments) bytes += a.size() + 1 + 8;
    return bytes;
}

uint64_t write_entry_block(X64Context& c, const Module& program, const std::vector<std::string>& arguments) {
    uint64_t top = c.r[RSP] - 128;
    const auto put = [&](const void* data, size_t bytes, uint64_t alignment) {
        top = (top - bytes) & ~(alignment - 1);
        std::memcpy(X64_MEM(top), data, bytes);
        return top;
    };
    const uint64_t path = put(program.path.c_str(), program.path.size() + 1, 1);
    std::vector<uint64_t> argv = {path};
    for (const std::string& a : arguments) argv.push_back(put(a.c_str(), a.size() + 1, 1));
    uint32_t canary[kCanarySize / 4];
    std::random_device random;
    for (uint32_t& w : canary) w = random();
    const uint64_t canary_at = put(canary, sizeof canary, 16);
    const uint64_t page_sizes[3] = {0x4000, 0x200000, 0};
    const uint64_t page_sizes_at = put(page_sizes, sizeof page_sizes, 16);

    std::vector<uint64_t> block = {argv.size()};
    block.insert(block.end(), argv.begin(), argv.end());
    block.insert(block.end(), {0, 0});                                  // the end of argv, and an environment without anything
    // The program headers are not in memory on this console: their address is 0. So is the base of the interpreter, which is not at an address a program can use.
    const uint64_t values[][2] = {
        {kProgramHeaders, 0}, {kProgramHeaderBytes, 0x38}, {kProgramHeaderCount, static_cast<const Image&>(program).file.segments.size()}, {kPageBytes, 0x4000}, {kFlags, 0},
        {kEntry, program.entry}, {kBase, 0}, {kProgramPath, path}, {kSystemRelease, 900044}, {kCanary, canary_at}, {kCanaryBytes, kCanarySize}, {kProcessors, 8},
        {kPageSizes, page_sizes_at}, {kPageSizesBytes, sizeof page_sizes}, {kStackProtection, 3}, {kEnd, 0}};
    for (const auto& v : values) block.insert(block.end(), {v[0], v[1]});
    c.r[RSP] = put(block.data(), block.size() * 8, 16);
    return c.r[RSP];
}

}  // namespace nue::legacy::ps4::process
