// The interpreter's R3000A against SingleStepTests/r3000 (https://github.com/SingleStepTests/r3000, commit 51e227447d0b93882a8f13c87c6cee72819efdd3; MIT, copyright (c) 2025 SingleStepTests): 55 instructions with 1000
// cases each, every one a whole processor at random before and after one instruction, with what is on its way: a branch whose slot this is, a load that arrives now. The files are not in the repository. The test reads
// the folder that NUE_R3000_TESTS names, the one with the *.json.bin files (v1), and without it says that it was skipped.
//
// The vectors come from an emulator, not from a console, so they are a second opinion: the only one for a branch in the slot of a branch on this processor. Accesses at addresses that are no multiple of their size raise an
// address error there. The layers do not have it (README.md of the module): these cases are counted and not looked at.
#include "nue_test.h"
#include "run.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace nue::legacy::mips;

namespace {

constexpr uint32_t kHandler = 0x80000080;                                // where an exception goes
enum Cause : uint32_t { none = 0, address_load = 4, address_store = 5, syscall_ = 8, break_ = 9, overflow_ = 12 };

struct State {
    uint32_t r[32], hi, lo, epc, tar, cause, pc, target, slot, taken;
    int32_t late;                                                        // the register that a load is on its way to, -1: none
    uint32_t late_value;
};
struct Access { uint64_t value; uint32_t what; uint64_t address; uint32_t bytes; };      // what: 1 read, 2 write, 4 the instruction
struct Case { std::string name; uint32_t word = 0; State before = {}, after = {}; std::vector<Access> accesses; };

// The file is little-endian and packed (the repository's README.md and transcode_json.py)
class Reader {
public:
    explicit Reader(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
    bool good() const { return good_; }
    bool ended() const { return at_ == bytes_.size(); }
    template <class T> T number() {
        T v{};
        if (bytes_.size() - at_ < sizeof(T)) { good_ = false; at_ = bytes_.size(); return v; }
        std::memcpy(&v, bytes_.data() + at_, sizeof v);
        at_ += sizeof v;
        return v;
    }
    std::string name() {                                                 // 50 letters behind their number
        const uint8_t size = number<uint8_t>();
        std::string s;
        for (unsigned k = 0; k < 50; ++k) if (const char c = number<char>(); k < size) s += c;
        return s;
    }
    State state() {
        State s;
        for (uint32_t& r : s.r) r = number<uint32_t>();
        for (uint32_t* v : {&s.hi, &s.lo, &s.epc, &s.tar, &s.cause, &s.pc, &s.target, &s.slot, &s.taken}) *v = number<uint32_t>();
        s.late = number<int32_t>();
        s.late_value = number<uint32_t>();
        return s;
    }
    Case next() {
        Case c;
        c.name = name();
        c.word = number<uint32_t>();
        number<uint32_t>();                                              // the address of the instruction, which is before.pc
        c.before = state();
        c.after = state();
        const uint32_t count = number<uint32_t>();
        for (uint32_t k = 0; k < count && good_; ++k) {
            Access a;
            a.value = number<uint64_t>();
            a.what = number<uint32_t>();
            a.address = number<uint64_t>();
            a.bytes = number<uint32_t>();
            c.accesses.push_back(a);
        }
        return c;
    }
private:
    std::vector<uint8_t> bytes_;
    size_t at_ = 0;
    bool good_ = true;
};

// The instruction is everywhere; loads and stores go to the host.
struct Bus {
    static constexpr bool big_endian = false, has_devices = true;
    static constexpr uint32_t code_mask = 0xFFFFFFFFu;
    static constexpr uint32_t fold(uint32_t address) { return address & 4u; }
    static constexpr bool is_device(uint32_t) { return true; }
};

struct Byte { uint32_t address; uint8_t value; bool operator==(const Byte&) const = default; };
void take_apart(std::vector<Byte>& to, uint64_t address, uint64_t value, unsigned bytes) { for (unsigned k = 0; k < bytes; ++k) to.push_back({uint32_t(address) + k, uint8_t(value >> 8 * k)}); }
void sort(std::vector<Byte>& bytes) { std::sort(bytes.begin(), bytes.end(), [](const Byte& a, const Byte& b) { return a.address < b.address; }); }

class Memory final : public Host<R3000Context> {
public:
    std::vector<Byte> readable, written;
    Cause cause = none;
    std::string unknown;

    explicit Memory(const Case& c) { for (const Access& a : c.accesses) if (a.what & 1) take_apart(readable, a.address, a.value, a.bytes); }

    void run(R3000Context&, uint8_t*, uint32_t) override {}
    void missing(R3000Context&, uint8_t*) override {}
    void checkpoint(R3000Context&, uint8_t*) override {}
    void syscall(R3000Context& ctx, uint8_t*, uint32_t, uint32_t) override { raise(ctx, syscall_); }
    void breakpoint(R3000Context& ctx, uint8_t*, uint32_t, uint32_t) override { raise(ctx, break_); }
    void overflow(R3000Context& ctx, uint8_t*, uint32_t) override { raise(ctx, overflow_); }
    uint64_t device_read(R3000Context&, uint32_t address, unsigned bytes) override {
        uint64_t v = 0;                                                  // lwl and lwr read the whole word here, and use the bytes that the vector's bus has
        for (const Byte& b : readable) if (b.address - address < bytes) v |= uint64_t(b.value) << 8 * (b.address - address);
        return v;
    }
    void device_write(R3000Context&, uint32_t address, uint64_t value, unsigned bytes) override { take_apart(written, address, value, bytes); }
    void unimplemented(R3000Context&, uint32_t, const char* what) override { unknown = what; }

private:
    void raise(R3000Context& ctx, Cause c) { cause = c; ctx.pc = kHandler; }
};

std::string number(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "%08X", unsigned(v));
    return text;
}

// What is different after the instruction; "" when nothing is
std::string run(const Interpreter<R3000Context, Bus>& interpreter, const Case& c) {
    alignas(16) uint8_t memory[16];
    for (unsigned k = 0; k < 4; ++k) store_memory<FlatMemory, uint32_t>(memory, 4 * k, c.word);
    Memory host(c);
    R3000Context ctx{};
    ctx.host = &host;
    for (unsigned n = 0; n < 32; ++n) ctx.r[n].u32 = c.before.r[n];
    ctx.hi.u32 = c.before.hi;
    ctx.lo.u32 = c.before.lo;
    ctx.pc = c.before.pc;
    interp::Pending pending;
    pending.slot = c.before.slot != 0;
    pending.taken = pending.slot && c.before.taken != 0;
    pending.target = c.before.target;
    pending.late = c.before.late > 0 ? unsigned(c.before.late) : 0;
    pending.late_value = c.before.late_value;
    interpreter.step(ctx, memory, pending);

    std::string text = host.unknown;
    const auto compare = [&text](const std::string& what, uint32_t got, uint32_t wanted) { if (got != wanted) text += " " + what + " " + number(got) + " instead of " + number(wanted); };
    for (unsigned n = 0; n < 32; ++n) compare("r" + std::to_string(n), ctx.r[n].u32, c.after.r[n]);
    compare("hi", ctx.hi.u32, c.after.hi);
    compare("lo", ctx.lo.u32, c.after.lo);
    compare("pc", ctx.pc, c.after.pc);
    if (host.cause != none) {
        compare("cause", host.cause, c.after.cause >> 2 & 31);
        return text;
    }
    compare("slot", pending.slot, c.after.slot);
    if (pending.slot) {
        compare("taken", pending.taken, c.after.taken);
        compare("target", pending.target, c.after.target);
    }
    compare("late register", pending.late, c.after.late > 0 ? uint32_t(c.after.late) : 0u);          // a load to $0 is on its way to nowhere
    if (pending.late) compare("late value", pending.late_value, c.after.late_value);
    std::vector<Byte> wanted;
    for (const Access& a : c.accesses) if (a.what & 2) take_apart(wanted, a.address, a.value, a.bytes);
    sort(wanted);
    sort(host.written);
    if (wanted != host.written) text += " other bytes written";
    return text;
}

std::vector<uint8_t> contents(const std::filesystem::path& path) {
    std::vector<uint8_t> bytes;
    if (std::FILE* f = std::fopen(path.string().c_str(), "rb")) {
        uint8_t block[65536];
        for (size_t n; (n = std::fread(block, 1, sizeof block, f)) > 0;) bytes.insert(bytes.end(), block, block + n);
        std::fclose(f);
    }
    return bytes;
}

const char* folder() { return std::getenv("NUE_R3000_TESTS"); }

}  // namespace

TEST_CASE(single_steps) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(folder(), error)) if (entry.path().filename().string().ends_with(".json.bin")) files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    CHECK(!error);
    CHECK(!files.empty());

    const Interpreter<R3000Context, Bus> interpreter;
    unsigned cases = 0, wrong = 0, misaligned = 0;
    for (const std::filesystem::path& path : files) {
        Reader reader(contents(path));
        const int32_t count = reader.number<int32_t>();
        unsigned here = 0;
        for (int32_t k = 0; k < count && reader.good(); ++k) {
            const Case c = reader.next();
            if (!reader.good()) break;
            ++cases;
            const uint32_t cause = c.after.cause >> 2 & 31;
            if (c.after.pc == kHandler && (cause == address_load || cause == address_store)) { ++misaligned; continue; }
            const std::string text = run(interpreter, c);
            if (text.empty()) continue;
            ++wrong;
            if (++here <= 3) std::printf("  %s, %s (%08X):%s\n", path.filename().string().c_str(), c.name.c_str(), unsigned(c.word), text.c_str());
        }
        CHECK(reader.good() && reader.ended() && count > 0);
    }
    std::printf("  %zu files, %u cases, %u wrong, %u address errors left out\n", files.size(), cases, wrong, misaligned);
    CHECK_EQ(wrong, 0u);
}

TEST_MAIN_BEGIN
if (!folder()) { std::printf("skipped: NUE_R3000_TESTS does not name the folder with the vectors of SingleStepTests/r3000 (v1)\n"); return 77; }
RUN(single_steps);
TEST_MAIN_END
