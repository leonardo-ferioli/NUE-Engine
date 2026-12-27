// Where a quantised load or store goes: every form of the address, a GQR that the guest writes, addresses that belong to the bridge, and the write-gather pipe.
#include "quantized/harness.hpp"

namespace nue::legacy::ppc::test {
namespace {
constexpr uint32_t kPipe = 0xCC008000, kLockedCache = 0xE0000000;
constexpr bool kSlow = PPC_SLOW_ABOVE != 0;                             // recompiled as for GameCube and Wii

// Two values of each type, as they lie in memory and as doubles.
struct Sample { uint32_t type, scale, raw[2]; uint64_t value[2]; };
const Sample kSamples[] = {
    {0, 0, {0x3FC00000, 0xC0000000}, {0x3FF8000000000000, 0xC000000000000000}},
    {4, 4, {0x18, 0xFF}, {0x3FF8000000000000, 0x402FE00000000000}},     // 1.5, 15.9375
    {5, 60, {0x0102, 0xFFFF}, {0x40B0200000000000, 0x412FFFE000000000}},                                     // 258 * 16, 65535 * 16
    {6, 1, {0x03, 0xFE}, {0x3FF8000000000000, 0xBFF0000000000000}},
    {7, 8, {0x0180, 0xFF00}, {0x3FF8000000000000, 0xBFF0000000000000}}};
uint32_t both_gqr(const Sample& s) { return load_gqr(s.type, s.scale) | store_gqr(s.type, s.scale); }
uint64_t joined(const Sample& s, int w) { return w ? s.raw[0] : uint64_t(s.raw[0]) << 8 * value_bytes(s.type) | s.raw[1]; }
}  // namespace

void every_address() {
    Machine& m = machine();
    struct Form { const char* name; uint32_t r4, r5, address; bool update; };
    constexpr Form kForms[] = {{"offset -2048", 0x1000, 0, 0x800, false}, {"offset -9", 0x1000, 0, 0xFF7, false}, {"offset 2047", 0x1000, 0, 0x17FF, false}, {"absolute", 0x1234, 0, 0x100, false},
        {"update", 0x1000, 0, 0xFEC, true}, {"indexed", 0x1000, 0xFFFFFFF0, 0xFF0, false}, {"indexed absolute", 0x1234, 0x900, 0x900, false}, {"indexed update", 0x1000, 0x204, 0x1204, true}};
    for (const Sample& s : kSamples)
        for (const uint32_t gqr : {0u, 5u})
            for (int w = 0; w < 2; ++w)
                for (const Form& f : kForms) {
                    const uint32_t bytes = value_bytes(s.type);
                    const std::string end = " " + std::to_string(gqr) + " " + std::to_string(w);
                    m.ctx.gqr[gqr] = both_gqr(s);
                    m.put(f.address, bytes, s.raw[0]);
                    m.put(f.address + bytes, bytes, s.raw[1]);
                    m.ctx.r4.u64 = f.r4;
                    m.ctx.r5.u64 = f.r5;
                    m.set_pair(3, 0, 0);
                    m.call(std::string(f.name) + " l" + end);
                    CHECK_EQ(m.ctx.f3.u64, s.value[0]);
                    CHECK_EQ(m.ctx.f3.ps1_u64, w ? 0x3FF0000000000000ull : s.value[1]);
                    CHECK_EQ(m.ctx.r4.u32, f.update ? f.address : f.r4);
                    CHECK_EQ(m.ctx.r5.u32, f.r5);

                    m.put(f.address, bytes, 0);
                    m.put(f.address + bytes, bytes, 0);
                    m.ctx.r4.u64 = f.r4;
                    m.set_pair(3, s.value[0], s.value[1]);
                    m.call(std::string(f.name) + " st" + end);
                    CHECK_EQ(m.get(f.address, bytes), s.raw[0]);
                    CHECK_EQ(m.get(f.address + bytes, bytes), w ? 0u : s.raw[1]);
                    CHECK_EQ(m.ctx.r4.u32, f.update ? f.address : f.r4);
                    CHECK_EQ(m.ctx.r5.u32, f.r5);
                    CHECK(m.asked().empty());
                }
}

void a_register_the_guest_writes() {
    Machine& m = machine();
    for (int n = 0; n < 8; ++n)
        for (const std::string name : {"written ", "written by the user "}) {
            if (guest_module.cpu != Cpu::Espresso && name != "written ") continue;
            for (uint32_t& g : m.ctx.gqr) g = 0x3F073F07;
            m.ctx.r3.u64 = load_gqr(4, 4) | store_gqr(7, 3);            // u8 with four bits of fraction, s16 with three
            m.ctx.r4.u64 = 0x400;
            m.put(0x400, 2, 0x1028);
            m.call(name + std::to_string(n));
            CHECK_EQ(m.get(0x410, 4), 0x00080014u);                     // 1 and 2.5
            for (int k = 0; k < 8; ++k) CHECK_EQ(m.ctx.gqr[k], k == n ? m.ctx.r3.u32 : 0x3F073F07u);
        }
}

void what_the_bridge_sees() {                                           // one access of the whole width, as on the console, and none for what lies below the limit
    if (!kSlow) return;
    Machine& m = machine();
    for (const Sample& s : kSamples)
        for (const uint32_t address : {0xC0000000u, 0xCC005000u, kLockedCache + 0x7, 0xFFFFFFF0u})
            for (const char* gqr : {"0", "3"})
                for (int w = 0; w < 2; ++w) {
                    const std::string end = std::string(" ") + gqr + " " + std::to_string(w);
                    const uint32_t bytes = value_bytes(s.type) * (w ? 1 : 2);
                    m.ctx.gqr[*gqr - '0'] = both_gqr(s);
                    m.ctx.r4.u64 = address;
                    m.answer() = joined(s, w);
                    m.call("load" + end);
                    CHECK(m.asked().size() == 1 && !m.asked()[0].store && m.asked()[0].address == address && m.asked()[0].bytes == bytes);
                    CHECK_EQ(m.ctx.f3.u64, s.value[0]);
                    CHECK_EQ(m.ctx.f3.ps1_u64, w ? 0x3FF0000000000000ull : s.value[1]);
                    m.set_pair(3, s.value[0], s.value[1]);
                    m.call("store" + end);
                    CHECK(m.asked().size() == 1 && m.asked()[0].store && m.asked()[0].address == address && m.asked()[0].bytes == bytes);
                    if (!m.asked().empty()) CHECK_EQ(m.asked()[0].value, joined(s, w));
                }
    m.ctx.r4.u64 = kLockedCache;
    m.ctx.r5.u64 = 0x47;
    m.call("dcbz_l");                                                   // the line of the locked cache, in pieces of eight bytes
    CHECK_EQ(m.asked().size(), size_t(4));
    for (size_t n = 0; n < m.asked().size(); ++n) CHECK(m.asked()[n].store && m.asked()[n].address == kLockedCache + 0x40 + 8 * n && m.asked()[n].value == 0 && m.asked()[n].bytes == 8);
}

void the_pipe() {                                                       // both values at the same address, not the second one behind it
    if (!kSlow) return;
    Machine& m = machine();
    CHECK_EQ(m.pipe.count, 0u);
    for (const Sample& s : kSamples)
        for (const uint32_t address : {kPipe, kPipe + 4})               // the pipe is 32 bytes of addresses
            for (const char* gqr : {"0", "3"})
                for (int w = 0; w < 2; ++w) {
                    const uint32_t bytes = value_bytes(s.type) * (w ? 1 : 2);
                    m.ctx.gqr[*gqr - '0'] = both_gqr(s);
                    m.ctx.r4.u64 = address;
                    m.set_pair(3, s.value[0], s.value[1]);
                    m.pipe.count = 0;
                    m.call(std::string("store ") + gqr + " " + std::to_string(w));
                    CHECK(m.asked().empty());
                    CHECK_EQ(m.pipe.count, bytes);
                    uint64_t v = 0;
                    for (uint32_t n = 0; n < bytes; ++n) v = v << 8 | m.pipe.bytes[n];
                    CHECK_EQ(v, joined(s, w));
                }
    // Vertices of 19 bytes: a position in floats, a direction in s16, three colours in u8.
    m.pipe.count = 0;
    m.sent().clear();
    m.ctx.r4.u64 = kPipe;
    m.ctx.gqr[0] = 0;
    m.ctx.gqr[5] = store_gqr(7, 8);
    m.ctx.gqr[6] = store_gqr(4, 4);
    m.set_pair(1, 0x3FF8000000000000, 0xC000000000000000);              // 1.5, -2
    m.set_pair(2, 0x3FE0000000000000, 0x4000000000000000);              // 0.5, 2
    m.set_pair(3, 0x3FF0000000000000, 0xBFE0000000000000);              // 1, -0.5
    for (int n = 0; n < 7; ++n) m.call("vertex");
    CHECK(m.asked().empty());
    CHECK_EQ(m.sent().size(), size_t(128));
    CHECK_EQ(m.pipe.count, 5u);
    m.sent().append(reinterpret_cast<const char*>(m.pipe.bytes), m.pipe.count);
    const std::string vertex("\x3F\xC0\x00\x00\xC0\x00\x00\x00\x3F\x00\x00\x00\x01\x00\xFF\x80\x18\x08\x20", 19);
    CHECK_EQ(m.sent().size(), size_t(7 * 19));
    for (size_t n = 0; n < 7; ++n) CHECK(m.sent().compare(n * 19, 19, vertex) == 0);
    m.pipe.count = 0;
}

}  // namespace nue::legacy::ppc::test
