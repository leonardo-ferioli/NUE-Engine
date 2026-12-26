#include "judge.hpp"

#include <cstdio>
#include <cstdlib>

namespace nue::x64test {

uint64_t hash_of(const uint8_t* memory) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < kMemory; ++i) h = (h ^ memory[i]) * 0x100000001B3ull;
    return h;
}

bool Judge::open(const char* family, std::string& why) {
    const char* record = std::getenv("NUE_X64_RECORD");
    const char* recorded = std::getenv("NUE_X64_RECORDED");
    if (recorded && *recorded) {
        path_ = std::string(recorded) + "/" + family + ".bin";
        std::FILE* f = std::fopen(path_.c_str(), "rb");
        if (!f) { why = "nothing was recorded in " + path_; return false; }
        uint8_t part[65536];
        for (size_t n; (n = std::fread(part, 1, sizeof part, f)) != 0;) data_.insert(data_.end(), part, part + n);
        std::fclose(f);
        reading_ = true;
        return true;
    }
    if (!native_.available()) { why = "this host cannot run x86-64 code, and there is no recording (NUE_X64_RECORDED)"; return false; }
    if (record && *record) { path_ = std::string(record) + "/" + family + ".bin"; writing_ = true; }
    return true;
}

Judge::~Judge() {
    if (!writing_) return;
    std::FILE* f = std::fopen(path_.c_str(), "wb");
    if (!f || std::fwrite(data_.data(), 1, data_.size(), f) != data_.size() || std::fclose(f) != 0) { std::printf("cannot write %s\n", path_.c_str()); std::exit(1); }
}

bool Judge::begin_case(bool here) {
    if (reading_) return take<uint8_t>() != 0;
    if (writing_) put(uint8_t(here));
    return here;
}

bool Judge::trapped(bool ours) {
    if (reading_) return (take<uint8_t>() != 0) == ours;
    if (writing_) put(uint8_t(ours));
    return true;
}

uint64_t Judge::run(const X64Context& start, X64Context& c, uint8_t* memory) {
    if (reading_) {
        c = start;
        const uint32_t changed = take<uint32_t>();
        for (int i = 0; i < 16; ++i) if (changed >> i & 1) c.r[i] = take<uint64_t>();
        for (int i = 0; i < 16; ++i) if (changed >> (16 + i) & 1) c.v[i] = take<V256>();
        x64_set_flags_word(c, take<uint32_t>());
        c.mxcsr = take<uint32_t>();
        return take<uint64_t>();
    }
    c = start;
    native_.run(c);
    const uint64_t hash = hash_of(memory);
    if (writing_) {
        uint32_t changed = 0;
        for (int i = 0; i < 16; ++i) changed |= uint32_t(c.r[i] != start.r[i]) << i | uint32_t(std::memcmp(&c.v[i], &start.v[i], 32) != 0) << (16 + i);
        put(changed);
        for (int i = 0; i < 16; ++i) if (changed >> i & 1) put(c.r[i]);
        for (int i = 0; i < 16; ++i) if (changed >> (16 + i) & 1) put(c.v[i]);
        put(uint32_t(x64_flags_word(c)));
        put(c.mxcsr);
        put(hash);
    }
    return hash;
}

}  // namespace nue::x64test
