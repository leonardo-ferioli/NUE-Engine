// SingleStepTests/m68000 (MIT), 317,500 steps that MAME's microcode simulation of the chip took: https://github.com/SingleStepTests/m68000. The files are not in this repository. With NUE_M68K_STEPS set to their folder
// (v1, with its .json.bin files) this runs them all; without it the test is skipped. src/legacy/m68k/ci/single_steps.sh fetches them and does it.
//
// Compared: registers, memory, clocks, and the accesses to data in their order. The chip reads its program two words ahead and the processor here does not: the program counter of the files is 4 further (not after `stop`),
// and the reads of the program are not looked at.
#include "m68k_support.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace m68k_test;

namespace {

// The files are little endian: blocks with a length and a number that says what they are.
struct Reader {
    std::vector<uint8_t> bytes;
    size_t at = 0;
    bool good = true;
    uint8_t byte() {
        if (at >= bytes.size()) { good = false; return 0; }
        return bytes[at++];
    }
    uint32_t half() { const uint32_t low = byte(); return low | uint32_t(byte()) << 8; }
    uint32_t word() { const uint32_t low = half(); return low | half() << 16; }
    void block(uint32_t mark) {
        word();
        if (word() != mark) good = false;
    }
};

struct Written { uint32_t address; uint16_t value; };
struct Machine16 { Registers r; uint32_t prefetch[2] = {}; std::vector<Written> memory; };

void read_state(Reader& in, Machine16& s) {
    in.block(0x01234567);
    for (uint32_t& d_ : s.r.d) d_ = in.word();
    for (int i = 0; i < 7; ++i) s.r.a[i] = in.word();
    s.r.usp = in.word();
    s.r.ssp = in.word();
    s.r.sr = uint16_t(in.word());
    s.r.pc = in.word();
    s.r.a[7] = s.r.sr & 0x2000 ? s.r.ssp : s.r.usp;
    for (uint32_t& p : s.prefetch) p = in.word();
    s.memory.resize(std::min<size_t>(in.word(), in.bytes.size()));
    for (Written& w : s.memory) {
        w.address = in.word();
        w.value = uint16_t(in.half());
    }
}

// 16 MiB, flat.
struct Flat : Bus {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x1000000);
    std::vector<Access> log;
    uint8_t read8(uint32_t address) override { log.push_back({'r', address, 1, 0}); return bytes[address]; }
    uint16_t read16(uint32_t address) override { log.push_back({'r', address, 2, 0}); return get(address); }
    void write8(uint32_t address, uint8_t value) override { log.push_back({'w', address, 1, value}); bytes[address] = value; }
    void write16(uint32_t address, uint16_t value) override { log.push_back({'w', address, 2, value}); put(address, value); }
    uint16_t get(uint32_t address) const { return uint16_t(bytes[address] << 8 | bytes[address + 1]); }
    void put(uint32_t address, uint16_t value) { bytes[address] = uint8_t(value >> 8); bytes[address + 1] = uint8_t(value); }
};

// The accesses of the file, all of them, and in this order; between them there may be reads of the program.
bool in_order(const std::vector<Access>& expected, const std::vector<Access>& seen) {
    size_t i = 0;
    for (const Access& access : seen) {
        if (i < expected.size() && access.kind == expected[i].kind && access.address == expected[i].address && access.bytes == expected[i].bytes) { ++i; continue; }
        if (access.kind == 'w') return false;
    }
    return i == expected.size();
}

int run_file(const std::filesystem::path& path, Flat& memory, M68000& cpu, int& told) {
    std::ifstream file(path, std::ios::binary);
    Reader in;
    in.bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    if (in.word() != 0x1A3F5D71) return -1;
    const uint32_t count = in.word();
    int bad = 0;
    for (uint32_t n = 0; n < count; ++n) {
        in.block(0xABC12367);
        in.block(0x89ABCDEF);
        std::string name(std::min<size_t>(in.word(), 256), ' ');
        for (char& c : name) c = char(in.byte());
        Machine16 first, last;
        read_state(in, first);
        read_state(in, last);
        in.block(0x456789AB);
        const uint32_t clocks = in.word(), transactions = in.word();
        std::vector<Access> accesses;
        for (uint32_t t = 0; t < transactions && in.good; ++t) {
            const unsigned kind = in.byte();                        // 0 idle, 1 write, 2 read, 3 the write of tas, 4 and 5 an odd address, which does not leave the chip
            in.word();
            if (kind == 0) continue;
            const uint32_t function = in.word(), address = in.word();
            in.word();
            const uint32_t upper = in.word(), lower = in.word();
            const bool data = (function & 3) == 1;
            if (kind == 1 || kind == 3 || (kind == 2 && data)) accesses.push_back({kind == 2 ? 'r' : 'w', address | (upper ? 0u : 1u), upper && lower ? 2u : 1u, 0});
        }
        if (!in.good) return -1;

        const uint32_t start = first.r.pc - 4;
        for (const Written& w : first.memory) memory.put(w.address & 0xFFFFFE, w.value);
        memory.put(start & 0xFFFFFE, uint16_t(first.prefetch[0]));
        memory.put((start + 2) & 0xFFFFFE, uint16_t(first.prefetch[1]));
        first.r.pc = start;
        memory.log.clear();
        cpu.set_registers(first.r);
        const int took = cpu.run(1);
        Registers r = cpu.registers();
        if (cpu.state() != State::stopped) r.pc += 4;
        std::string wrong;
        for (int i = 0; i < 8; ++i) if (r.d[i] != last.r.d[i]) wrong += " d" + std::to_string(i);
        for (int i = 0; i < 7; ++i) if (r.a[i] != last.r.a[i]) wrong += " a" + std::to_string(i);
        if (r.usp != last.r.usp) wrong += " usp";
        if (r.ssp != last.r.ssp) wrong += " ssp";
        if (r.sr != last.r.sr) wrong += " sr";
        if (r.pc != last.r.pc) wrong += " pc";
        if (uint32_t(took) != clocks) wrong += " clocks " + std::to_string(took) + " for " + std::to_string(clocks);
        for (const Written& w : last.memory) if (memory.get(w.address & 0xFFFFFE) != w.value) { wrong += " memory"; break; }
        if (!in_order(accesses, memory.log)) wrong += " accesses";
        for (const Written& w : first.memory) memory.put(w.address & 0xFFFFFE, 0);
        memory.put(start & 0xFFFFFE, 0);
        memory.put((start + 2) & 0xFFFFFE, 0);
        for (const Access& access : memory.log) if (access.kind == 'w') memory.put(access.address & 0xFFFFFE, 0);
        if (wrong.empty()) continue;
        ++bad;
        if (++told <= 60) std::printf("  FAIL %s, %s:%s\n", path.filename().string().c_str(), name.c_str(), wrong.c_str());
    }
    std::printf("  %-28s %5u steps, %d wrong\n", path.filename().string().c_str(), unsigned(count), bad);
    return bad;
}

}  // namespace

int main() {
    const char* folder = std::getenv("NUE_M68K_STEPS");
    if (!folder || !*folder) {
        std::printf("NUE_M68K_STEPS is not set: skipped\n");
        return 77;
    }
    std::error_code error;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) if (entry.path().filename().string().ends_with(".json.bin")) files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    Flat memory;
    M68000 cpu(memory);
    int told = 0;
    for (const auto& path : files) {
        ++nue_test::checks();
        if (run_file(path, memory, cpu, told) != 0) ++nue_test::failures();
    }
    std::printf("%d files, %d with mistakes\n", nue_test::checks(), nue_test::failures());
    return files.empty() || nue_test::failures() ? 1 : 0;
}
