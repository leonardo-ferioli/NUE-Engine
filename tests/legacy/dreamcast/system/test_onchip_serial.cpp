// SCIF. Times are counted from the bits of a byte and the formula of the speed: 50 MHz / (32 * (SCBRR2 + 1) * 4^CKS) bits a second.
#include "onchip_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
namespace machine = nue::legacy::machine;

namespace {

constexpr uint32_t kDr = 0x01, kRdf = 0x02, kTdfe = 0x20, kTend = 0x40;
constexpr uint64_t kBit = 4 * 32 * 13, kByte = 10 * kBit;          // SCBRR2 12, which is what KallistiOS writes for 115200 bits a second. Eight bits, one before and one behind them

// What is plugged in: writes down each byte with its moment.
class Listener final : public machine::SerialEnd {
public:
    explicit Listener(machine::Bus& bus) : bus_(bus) {}
    std::vector<std::pair<uint8_t, uint64_t>> got;
    bool room = true;
    void receive(uint8_t value) override { got.emplace_back(value, bus_.now()); }
    bool ready() override { return room; }
    std::string text() const { std::string s; for (const auto& g : got) s += char(g.first); return s; }

private:
    machine::Bus& bus_;
};

// As scif_init of KallistiOS sets the port up.
struct Port : Rig {
    explicit Port(uint32_t queues = 0x40, const system::OnChipSettings& settings = {}) : Rig(settings), other(bus) {
        chip.serial().connect(&other);
        set16(SCSCR2, 0);
        set16(SCFCR2, 6);
        set16(SCSMR2, 0);
        set8(SCBRR2, 12);
        set16(SCFCR2, queues);
        set16(SCSPTR2, 0);
        get16(SCFSR2);
        set16(SCFSR2, 0x60);
        get16(SCLSR2);
        set16(SCLSR2, 0);
        set16(SCSCR2, 0x30);
    }
    Listener other;
    void send(uint8_t value) { set8(SCFTDR2, value); }
    void come(const char* text) { while (*text) chip.serial().receive(uint8_t(*text++)); }
    void clear(uint32_t flags) { set16(SCFSR2, get16(SCFSR2) & ~flags); }
    uint32_t in() { return get16(SCFDR2) & 0x1F; }
    uint32_t out() { return get16(SCFDR2) >> 8 & 0x1F; }
};

}  // namespace

TEST_CASE(speeds) {
    Port c;
    machine::SerialPort& port = c.chip.serial();
    CHECK_EQ(port.byte_ticks(), kByte);
    c.set8(SCBRR2, 0);
    CHECK_EQ(port.byte_ticks(), uint64_t(10 * 128));               // the fastest: 1.5625 million bits a second
    c.set16(SCSMR2, 2);
    CHECK_EQ(port.byte_ticks(), uint64_t(10 * 128 * 16));
    c.set16(SCSMR2, 0x40);                                         // seven bits
    CHECK_EQ(port.byte_ticks(), uint64_t(9 * 128));
    c.set16(SCSMR2, 0x20 | 0x08);                                  // a bit of parity, and two at the end
    CHECK_EQ(port.byte_ticks(), uint64_t(12 * 128));
    c.set8(SCBRR2, 255);
    c.set16(SCSMR2, 3);
    CHECK_EQ(port.byte_ticks(), uint64_t(10 * 128) * 256 * 64);
}

TEST_CASE(bytes_at_the_speed_of_the_port) {
    Port c;
    c.spend(12345);
    const uint64_t begin = c.now();
    for (char letter : {'N', 'U', 'E'}) c.send(uint8_t(letter));
    CHECK_EQ(c.out(), 2u);                                         // the first one is on the wire already
    CHECK_EQ(c.next(), begin + kByte);
    c.clear(kTend);
    CHECK_EQ(c.get16(SCFSR2) & kTend, 0u);
    c.advance(kByte - 1);
    CHECK(c.other.got.empty());
    c.advance(1);
    CHECK_EQ(c.other.got.size(), size_t(1));
    c.advance(kByte);
    CHECK_EQ(c.out(), 0u);
    CHECK_EQ(c.get16(SCFSR2) & kTend, 0u);                         // the last one is on its way
    c.advance(kByte);
    CHECK_EQ(c.get16(SCFSR2) & kTend, kTend);
    CHECK_EQ(c.other.got.size(), size_t(3));
    for (size_t i = 0; i < c.other.got.size(); ++i) CHECK_EQ(c.other.got[i].second, begin + (i + 1) * kByte);
    CHECK(c.other.text() == "NUE");
    CHECK(c.nothing_armed());
}

TEST_CASE(a_full_queue) {
    LogOfChip log;
    Port c;
    for (unsigned i = 0; i < 17; ++i) c.send(uint8_t(i));          // one on the wire, sixteen behind it
    CHECK_EQ(c.out(), 16u);
    CHECK_EQ(log.with("SCFTDR2"), 0u);
    c.send(99);
    c.send(99);
    CHECK_EQ(c.out(), 16u);
    CHECK_EQ(log.with("SCFTDR2"), 1u);
    // TDFE: cleared, it stays down until only eight are left.
    c.clear(kTdfe);
    for (unsigned sent = 1; sent <= 17; ++sent) {
        CHECK_EQ(c.get16(SCFSR2) & kTdfe, 17 - sent <= 8 ? kTdfe : 0u);
        c.advance(kByte);
        CHECK_EQ(c.out(), sent < 16 ? 16 - sent : 0u);
    }
    CHECK_EQ(c.other.got.size(), size_t(17));
    c.clear(kTdfe | kTend);                                        // both say what is so, whatever the program writes
    CHECK_EQ(c.get16(SCFSR2) & (kTdfe | kTend), kTdfe | kTend);
}

TEST_CASE(a_program_that_writes_a_lot) {
    // scif_write and scif_flush of KallistiOS: wait for TDFE, write, clear both flags; at the end wait for TEND.
    Port c;
    std::string text;
    for (unsigned i = 0; i < 200; ++i) text += char('!' + i % 90);
    for (char letter : text) {
        while (!(c.get16(SCFSR2) & kTdfe)) c.advance(20);
        c.send(uint8_t(letter));
        c.set16(SCFSR2, c.get16(SCFSR2) & 0xFF9F);
    }
    c.set16(SCFSR2, c.get16(SCFSR2) & 0xBF);
    while (!(c.get16(SCFSR2) & kTend)) c.advance(20);
    CHECK(c.other.text() == text);
    CHECK_EQ(c.other.got.back().second, 200 * kByte);              // one behind the other, without a gap
}

TEST_CASE(what_comes) {
    Port c;                                                        // the program shall fetch four at a time
    c.come("abc");
    CHECK_EQ(c.in(), 3u);
    CHECK_EQ(c.get16(SCFSR2) & (kDr | kRdf), 0u);
    c.come("d");
    CHECK_EQ(c.get16(SCFSR2) & (kDr | kRdf), kRdf);
    c.clear(kRdf);                                                 // the reason is still there
    CHECK_EQ(c.get16(SCFSR2) & kRdf, kRdf);
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('a'));
    CHECK_EQ(c.in(), 3u);
    CHECK_EQ(c.get16(SCFSR2) & kRdf, kRdf);                        // up until the program clears it
    c.clear(kRdf);
    CHECK_EQ(c.get16(SCFSR2) & (kDr | kRdf), 0u);
    // Nothing more for the time of 15 bits: these three shall be fetched too.
    CHECK_EQ(c.next(), 15 * kBit);
    c.advance(15 * kBit - 1);
    CHECK_EQ(c.get16(SCFSR2) & kDr, 0u);
    c.advance(1);
    CHECK_EQ(c.get16(SCFSR2) & kDr, kDr);
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('b'));
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('c'));
    CHECK_EQ(c.in(), 1u);
    c.clear(kDr);                                                  // one is still there, and has been for long enough
    CHECK_EQ(c.get16(SCFSR2) & kDr, kDr);
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('d'));
    CHECK_EQ(c.in(), 0u);
    c.clear(kDr);
    CHECK_EQ(c.get16(SCFSR2) & kDr, 0u);
    CHECK(c.nothing_armed());
}

TEST_CASE(every_mark) {
    constexpr uint32_t kReceive[4] = {1, 4, 8, 14}, kSend[4] = {8, 4, 2, 1};
    for (uint32_t mark = 0; mark < 4; ++mark) {
        Port c(mark << 6 | mark << 4);
        for (uint32_t n = 1; n <= 16; ++n) {
            c.come("x");
            CHECK_EQ((c.get16(SCFSR2) & kRdf) != 0, n >= kReceive[mark]);
        }
        for (uint32_t n = 0; n < 17; ++n) c.send('x');
        c.clear(kTdfe);
        while (!(c.get16(SCFSR2) & kTdfe)) c.advance(kByte);
        CHECK_EQ(c.out(), kSend[mark]);
    }
}

TEST_CASE(one_too_many) {
    LogOfChip log;
    Port c;
    c.set16(IPRC, 0x0090);
    c.set16(SCSCR2, 0x30 | 0x08);                                  // REIE: interrupts for errors alone
    c.come("0123456789ABCDEF");
    CHECK_EQ(c.in(), 16u);
    CHECK_EQ(c.get16(SCLSR2), 0u);
    CHECK_EQ(c.pending().level, 0u);
    c.come("G");
    CHECK_EQ(c.in(), 16u);
    CHECK_EQ(c.get16(SCLSR2), 1u);
    CHECK_EQ(c.pending().level, 9u);
    CHECK_EQ(c.pending().code, 0x740u);
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('0'));
    c.come("H");                                                   // nothing more comes in until the flag is cleared
    CHECK_EQ(c.in(), 15u);
    c.set16(SCLSR2, 1);
    CHECK_EQ(c.get16(SCLSR2), 1u);
    c.set16(SCLSR2, 0);
    CHECK_EQ(c.pending().level, 0u);
    c.come("I");
    CHECK_EQ(c.in(), 16u);
    CHECK_EQ(log.with("SCLSR2"), 1u);
}

TEST_CASE(interrupts) {
    Port c;
    c.set16(IPRC, 0x0080);
    // To send: at once, since the queue is empty, and again when it is at the mark.
    c.set16(SCSCR2, 0x30 | 0x80);
    CHECK_EQ(c.pending().level, 8u);
    CHECK_EQ(c.pending().code, 0x760u);
    for (unsigned i = 0; i < 10; ++i) c.send(uint8_t(i));
    c.clear(kTdfe);
    CHECK_EQ(c.pending().level, 0u);
    c.advance(kByte - 1);
    CHECK_EQ(c.pending().level, 0u);
    c.advance(1);
    CHECK_EQ(c.pending().code, 0x760u);
    c.set16(SCSCR2, 0x30 | 0x40);                                  // and to receive
    CHECK_EQ(c.pending().level, 0u);
    c.come("ab");
    CHECK_EQ(c.pending().level, 0u);
    c.advance(15 * kBit);
    CHECK_EQ(c.pending().code, 0x720u);
    CHECK_EQ(c.pending().source, unsigned(kSerialReceive));
    CHECK_EQ(c.get16(SCFSR2) & (kDr | kRdf), kDr);
    c.get8(SCFRDR2);
    c.get8(SCFRDR2);
    CHECK_EQ(c.pending().code, 0x720u);
    c.clear(kDr);
    CHECK_EQ(c.pending().level, 0u);
    c.come("cdef");
    CHECK_EQ(c.pending().code, 0x720u);
    c.set16(SCSCR2, 0x30);
    CHECK_EQ(c.pending().level, 0u);
}

TEST_CASE(wires_that_hold_the_other_side) {
    Port c(0x40 | 0x08);                                           // MCE
    c.other.room = false;
    c.send('a');
    c.advance(10 * kByte);
    CHECK(c.other.got.empty());
    CHECK_EQ(c.get16(SCSPTR2) & 0x10, 0x10u);                      // the wire is high: wait
    c.other.room = true;
    CHECK_EQ(c.get16(SCSPTR2) & 0x10, 0u);
    c.advance(3 * kByte);
    CHECK(c.other.text() == "a");
    machine::SerialPort& port = c.chip.serial();
    CHECK(port.ready());
    c.come("0123456789ABCD");
    CHECK(port.ready());
    c.come("E");
    CHECK(!port.ready());                                          // one place is left for a byte that is on its way
    c.get8(SCFRDR2);
    CHECK(port.ready());
    c.set16(SCSCR2, 0x20);                                         // the program does not listen
    CHECK(!port.ready());
    c.come("F");
    CHECK_EQ(c.in(), 14u);
    // Without flow control the program may move the wire itself.
    c.set16(SCSCR2, 0x30);
    c.set16(SCFCR2, 0x40);
    c.set16(SCSPTR2, 0xC0);
    CHECK(!port.ready());
    c.set16(SCSPTR2, 0x80);
    CHECK(port.ready());
}

TEST_CASE(it_listens_to_itself) {
    Port c(0x01);
    c.send('a');
    c.send('b');
    c.come("z");                                                   // from outside nothing gets in
    c.advance(kByte);
    CHECK_EQ(c.in(), 1u);
    c.advance(kByte);
    CHECK_EQ(c.in(), 2u);
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('a'));
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('b'));
    CHECK_EQ(c.get8(SCFRDR2), uint32_t('b'));                      // an empty queue shows the last one
    CHECK(c.other.got.empty());
    c.set16(SCSMR2, 0x40);                                         // of a byte with seven bits only seven come
    c.send(0xE1);
    c.advance(kByte);
    CHECK_EQ(c.get8(SCFRDR2), 0x61u);
}

TEST_CASE(emptied_and_switched_off) {
    Port c;
    for (unsigned i = 0; i < 5; ++i) c.send(uint8_t('0' + i));
    c.come("abc");
    c.set16(SCFCR2, 0x46);
    CHECK_EQ(c.get16(SCFDR2), 0u);
    c.send('x');                                                   // while it is held empty nothing gets in
    c.come("y");
    CHECK_EQ(c.get16(SCFDR2), 0u);
    c.set16(SCFCR2, 0x40);
    c.advance(10 * kByte);
    CHECK(c.other.text() == "0");                                  // that one was on the wire
    c.set16(SCSCR2, 0x10);
    c.send('1');
    c.advance(10 * kByte);
    CHECK_EQ(c.out(), 1u);
    CHECK_EQ(c.get16(SCFSR2) & kTend, kTend);
    c.set16(SCSCR2, 0x30);                                         // it goes when sending is switched on
    c.advance(kByte);
    CHECK(c.other.text() == "01");
}

TEST_CASE(to_nobody) {
    LogOfChip log;
    system::OnChipSettings s;
    s.serial_line = 10;
    {
        Port c(0x40, s);
        c.chip.serial().connect(nullptr);
        const auto say = [&](const char* text) { while (*text) { c.send(uint8_t(*text++)); c.advance(kByte); } };
        say("hello\r\n");
        CHECK_EQ(log.with("serial port: hello"), 1u);
        say("\nabc\x01\n");
        CHECK_EQ(log.with("serial port: abc\\x01"), 1u);
        say("0123456789");                                         // a line without an end
        CHECK_EQ(log.with("serial port: 0123456789"), 1u);
        say("rest");
        CHECK_EQ(log.lines.size(), size_t(3));
        CHECK_EQ(c.get16(SCSPTR2) & 0x11, 0x11u);                  // both wires are high
    }
    CHECK_EQ(log.with("serial port: rest"), 1u);
}

TEST_CASE(by_dma) {
    // Channel 1 fetches what comes, a byte each time (RS 11), as home-made loaders do.
    Port c(0x00);                                                  // from the first byte on
    c.set16(IPRC, 0x0400);
    c.set32(SAR + 0x10, SCFRDR2);
    c.set32(DAR + 0x10, 0xAC123400);
    c.set32(DMATCR + 0x10, 5);
    c.set32(CHCR + 0x10, 1u << 14 | 11u << 8 | 1u << 4 | 4 | 1);
    c.come("over");
    CHECK_EQ(c.in(), 0u);
    CHECK_EQ(c.get32(DMATCR + 0x10), 1u);
    CHECK_EQ(c.pending().level, 0u);
    c.come("!and more");
    CHECK_EQ(c.in(), 8u);
    CHECK_EQ(c.pending().code, 0x660u);
    CHECK_EQ(c.get32(CHCR + 0x10) & 2, 2u);
    CHECK_EQ(c.get32(DAR + 0x10), 0xAC123405u);
    CHECK(std::string(reinterpret_cast<const char*>(c.bus.memory(0x0C123400, 5)), 5) == "over!");
    CHECK(c.bus.code_writes == (std::vector<std::pair<uint32_t, uint32_t>>{{0x0C123400u, 5u}}));
    // Channel 3 sends (RS 10): it keeps the queue above the mark, and the bytes go one behind the other.
    const std::string text = "thirty bytes, one after another";
    std::memcpy(c.bus.memory(0x0C200000, uint32_t(text.size())), text.data(), text.size());
    const uint64_t begin = c.now();
    c.set32(SAR + 0x30, 0x0C200000);
    c.set32(DAR + 0x30, 0x1FE8000C);                               // the same register, as a physical address
    c.set32(DMATCR + 0x30, uint32_t(text.size()));
    c.set32(CHCR + 0x30, 1u << 12 | 10u << 8 | 1u << 4 | 4 | 1);
    CHECK_EQ(c.out(), 9u);                                         // one more than the mark of eight
    CHECK_EQ(c.get32(CHCR + 0x30) & 2, 0u);
    c.advance(kByte * text.size());
    CHECK(c.other.text() == text);
    CHECK_EQ(c.other.got.back().second, begin + kByte * text.size());
    CHECK_EQ(c.get32(CHCR + 0x30) & 2, 2u);
    CHECK(c.up(kDma3));
}

TEST_CASE(two_ports_on_one_cable) {
    // The cable of the test is the two ports themselves: what one sends arrives at the other when its last bit is over.
    Port a, b;
    a.chip.serial().connect(&b.chip.serial());
    b.chip.serial().connect(&a.chip.serial());
    a.send('q');
    a.advance(kByte);
    CHECK_EQ(b.in(), 1u);
    CHECK_EQ(b.get8(SCFRDR2), uint32_t('q'));
    b.send('w');
    b.advance(kByte);
    CHECK_EQ(a.get8(SCFRDR2), uint32_t('w'));
    a.chip.serial().connect(nullptr);
    b.chip.serial().connect(nullptr);
}

TEST_MAIN_BEGIN
    RUN(speeds);
    RUN(bytes_at_the_speed_of_the_port);
    RUN(a_full_queue);
    RUN(a_program_that_writes_a_lot);
    RUN(what_comes);
    RUN(every_mark);
    RUN(one_too_many);
    RUN(interrupts);
    RUN(wires_that_hold_the_other_side);
    RUN(it_listens_to_itself);
    RUN(emptied_and_switched_off);
    RUN(to_nobody);
    RUN(by_dma);
    RUN(two_ports_on_one_cable);
TEST_MAIN_END
