// Linux and Android: physical memory is a file that only exists in memory (memfd, or ashmem through the NDK), as long as the console's and as heavy as what was written to it.
// mmap puts any page of it over whatever is at an address in one step, so no thread ever sees a hole that the title did not make.
#if defined(__linux__)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "memory/host.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>

#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#if defined(__ANDROID__)
#include <dlfcn.h>
#endif

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

namespace nue::legacy::ps4::memory {
namespace {

int host_bits(Access a) { return a == Access::ReadWrite ? PROT_READ | PROT_WRITE : a == Access::Read ? PROT_READ : PROT_NONE; }
void* pointer(uint64_t address) { return reinterpret_cast<void*>(static_cast<uintptr_t>(address)); }

int memory_file(uint64_t bytes, std::string* why) {
#if defined(__ANDROID__)
    // An app's filter of system calls may end the process for memfd_create before Android 11; this function is there from 8 on and takes what the system has.
    using Create = int (*)(const char* name, size_t size);
    if (void* library = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL)) {
        if (const auto create = reinterpret_cast<Create>(dlsym(library, "ASharedMemory_create"))) {
            const int file = create("nue-ps4-memory", size_t(bytes));
            if (file >= 0) return file;
            if (why) *why = std::string("ASharedMemory_create: ") + std::strerror(errno);
            return -1;
        }
    }
    if (why) *why = "this Android has no ASharedMemory_create";
    return -1;
#else
    const int file = int(syscall(SYS_memfd_create, "nue-ps4-memory", 1u /* MFD_CLOEXEC */));
    if (file < 0) { if (why) *why = std::string("memfd_create: ") + std::strerror(errno); return -1; }
    if (ftruncate(file, off_t(bytes)) == 0) return file;
    if (why) *why = std::string("ftruncate: ") + std::strerror(errno);
    close(file);
    return -1;
#endif
}

class FileMemory final : public HostMemory {
public:
    explicit FileMemory(int file) : file_(file) {}
    ~FileMemory() override {
        for (const Range& r : pieces_.parts(0, ~0ull)) munmap(pointer(r.first), size_t(r.size()));
        close(file_);
    }
    bool aliases() const override { return true; }
    uint64_t grain() const override { return kPage; }
    bool add_piece(uint64_t address, uint64_t size) override {
        void* at = mmap(pointer(address), size_t(size), PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
        if (at == MAP_FAILED) return false;
        if (at != pointer(address)) { munmap(at, size_t(size)); return false; }        // before Linux 4.17 the flag is not known, and the address a wish
        pieces_.add(address, address + size);
        return true;
    }
    bool commit(uint64_t address, uint64_t size, Access access) override {
        if (protect(address, size, access)) return true;
        clear(address, size);
        return false;
    }
    bool map(uint64_t address, uint64_t size, uint64_t offset, Access access) override {
        if (mmap(pointer(address), size_t(size), host_bits(access), MAP_SHARED | MAP_FIXED, file_, off_t(offset)) != MAP_FAILED) return true;
        clear(address, size);
        return false;
    }
    bool protect(uint64_t address, uint64_t size, Access access) override { return mprotect(pointer(address), size_t(size), host_bits(access)) == 0; }
    bool clear(uint64_t address, uint64_t size) override {
        return mmap(pointer(address), size_t(size), PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != MAP_FAILED;
    }

private:
    const int file_;
    RangeSet pieces_;
};

// The mappings of this process in order of address. False: the system does not show them.
template <typename F> bool each_mapping(F&& f) {
    std::FILE* maps = std::fopen("/proc/self/maps", "re");
    if (!maps) return false;
    char line[512];
    bool whole = true;                                                  // a long name goes on in the next piece of text
    while (std::fgets(line, sizeof line, maps)) {
        unsigned long long first = 0, end = 0;
        if (whole && std::sscanf(line, "%llx-%llx", &first, &end) == 2) f(uint64_t(first), uint64_t(end));
        whole = std::strchr(line, '\n') != nullptr;
    }
    std::fclose(maps);
    return true;
}

}  // namespace

std::unique_ptr<HostMemory> make_shared_memory(uint64_t physical_bytes, const PageTable&, std::mutex&, std::string* why) {
    const int file = memory_file(physical_bytes, why);
    if (file < 0) return nullptr;
    // once, at the end: that the size, the offset and the protections are taken
    void* last = physical_bytes >= kPage ? mmap(nullptr, size_t(kPage), PROT_READ | PROT_WRITE, MAP_SHARED, file, off_t(physical_bytes - kPage)) : MAP_FAILED;
    if (last == MAP_FAILED) {
        if (why) *why = std::string("mmap of shared memory: ") + std::strerror(errno);
        close(file);
        return nullptr;
    }
    munmap(last, size_t(kPage));
    return std::make_unique<FileMemory>(file);
}

std::vector<Range> free_host_ranges(uint64_t from, uint64_t to) {
    RangeSet taken;
    each_mapping([&](uint64_t first, uint64_t end) { taken.add(first, end); });
    return taken.gaps(from, to);
}

HostSpace host_space() {
    uint64_t top = 0;
    const bool shown = each_mapping([&](uint64_t, uint64_t end) { if (end < 1ull << 57) top = std::max(top, end); });       // the page above that is the kernel's
    HostSpace space;
    if (!shown || !top) { space.end = 1ull << 47; return space; }
    for (space.end = 1ull << 32; space.end < top;) space.end <<= 1;     // the stack is near the top, somewhere
    return space;
}

}  // namespace nue::legacy::ps4::memory
#endif
