// All of it, as a game uses it: the driver starts the chip through the expansion interface, gets an address, speaks with a server on this machine and hears of what
// arrives through the interrupt. The sequence is that of the driver of libogc.
#include "exi.hpp"
#include "guest.hpp"
#include "loopback.hpp"
#include "nue_legacy/gamecube/net/net.hpp"
#include "nue_test.h"
#include "third_party/libogc/challenge.hpp"

#include <deque>

using namespace guest;

namespace {
class Game {
public:
    explicit Game(const NetDesc& desc = {}) : device_(Broadband::create(machine_.machine, desc, [this] { ++changes; })), driver(*device_) {
        CHECK_EQ(driver.adapter(0, 4), 0x04020200u);
        driver.chip_write(0x60, 0);
        driver.adapter(0x0F);
        driver.chip_write(0x00, 1);
        driver.chip_write(0x00, 0);
        mac = driver.read(0x20, 6);
        revision_ = uint8_t(driver.adapter(1));
        driver.adapter_write(4, 0xD107, 2);
        driver.adapter_write(5, 0x4E);
        driver.chip_write(0x5B, driver.chip(0x5B) & ~0x80u);
        driver.chip_write(0x01, 0x16);
        driver.chip_write(0x03, 0x2E);
        driver.chip_write(0x50, 0x80);
        driver.chip_write(0x08, 0xFF);
        driver.adapter_write(2, 0xF8);
        for (const uint32_t reg : {0x0Cu, 0x0Au, 0x16u, 0x18u, 0x1Au}) driver.chip_write(reg, reg == 0x0C ? 0 : reg == 0x1A ? 15 : 1, 2);
        driver.chip_write(0x14, 8, 2);
        driver.chip_write(0x00, 0x08);
    }

    // The interrupt handler: what happened, until nothing did.
    void serve() {
        while (device_->interrupt()) {
            const uint32_t what = driver.adapter(3);
            driver.adapter_write(2, 0);
            if (what & 0x10) {
                driver.adapter_write(5, 0x4E);
                driver.adapter_write(9, bba::challenge_answer(driver.adapter(8, 4), revision_, 0xD107), 4);
                driver.adapter_write(3, 0x10);
            }
            if (what & 0x08) {
                proved = driver.adapter(11) == 1;
                driver.adapter_write(3, 0x08);
            }
            if (what & 0x80) {
                const uint32_t chip = driver.chip(0x09);
                if (chip & 0x04) sending_ = false;
                if (chip & 0x02) take();
                driver.chip_write(0x09, chip);
            }
            driver.adapter_write(2, 0xF8);
            ++interrupts;
        }
    }
    void send(const Bytes& frame) {
        driver.write(0x48, frame);
        sending_ = true;
        driver.chip_write(0x00, driver.chip(0x00) | 0x04);
        for (int i = 0; i < 1000 && sending_; ++i) step();
        CHECK(!sending_);
    }
    void step() {                                            // a twentieth of a millisecond
        machine_.clock.advance(machine_.clock.microseconds(50));
        serve();
    }
    // A frame that arrives, or an empty one when none does.
    Frame hear() {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (frames.empty() && std::chrono::steady_clock::now() < end) {
            device_->pump();
            step();
            step();
            if (frames.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(!frames.empty());
        if (frames.empty()) return {Bytes(14)};
        Frame f = std::move(frames.front());
        frames.pop_front();
        return f;
    }
    void ip(uint32_t from, uint32_t to, uint8_t protocol, View data) {
        Bytes f(6, 0xFF);
        put(f, mac);
        put16(f, 0x0800);
        put(f, Guest::packet(from, to, protocol, data));
        if (f.size() < 60) f.resize(60);
        send(f);
    }
    void udp(uint32_t from, uint16_t from_port, uint32_t to, uint16_t to_port, View data) { ip(from, to, kUdp, Guest::datagram(from, from_port, to, to_port, data)); }

private:
    void take() {
        while (driver.chip(0x16, 2) != driver.chip(0x18, 2)) {
            const uint32_t page = driver.chip(0x18, 2), word = driver.chip(page << 8, 4), length = (word >> 12 & 0xFFF) - 4, first = (page << 8) + 4;
            const uint32_t before = std::min(length, 0x1000 - first);
            Frame f{driver.read(first, before)};
            if (before < length) put(f.whole, driver.read(0x100, length - before));
            frames.push_back(std::move(f));
            driver.chip_write(0x18, word & 0xFFF, 2);
        }
    }
    dol::TestMachine machine_;
    std::unique_ptr<Broadband> device_;
    bool sending_ = false;
    uint8_t revision_ = 0;

public:
    exi::Driver driver;
    std::deque<Frame> frames;
    Bytes mac;
    int changes = 0, interrupts = 0;
    bool proved = false;
};
}  // namespace

TEST_CASE(start) {
    NetDesc desc;
    desc.mac[5] = 0x77;
    Game g(desc);
    CHECK(g.mac == (Bytes{0x00, 0x09, 0xBF, 0x01, 0x02, 0x77}));
    for (int i = 0; i < 100; ++i) g.step();
    CHECK(g.proved);
    CHECK(g.changes >= 4 && g.interrupts >= 2);
    CHECK(g.frames.empty());
}

TEST_CASE(a_game) {
    Game g;
    // Who gives addresses here?
    Bytes discover = {1, 1, 6, 0, 1, 2, 3, 4, 0, 0, 0x80, 0};
    discover.resize(28);
    put(discover, g.mac);
    discover.resize(236);
    put(discover, Bytes{0x63, 0x82, 0x53, 0x63, 53, 1, 1, 255});
    g.udp(0, 68, 0xFFFFFFFF, 67, discover);
    Frame f = g.hear();
    Packet p;
    Datagram d;
    CHECK(read(f, p, d) && d.to == 68 && d.data.size() >= 300);
    const uint32_t self = d.data.size() >= 20 ? get32(&d.data[16]) : 0;
    CHECK_EQ(self, kSelf);

    // Datagrams to a server of this machine and back, some of them long, over the end of the ring.
    uint16_t port = 0;
    loopback::Socket server = loopback::open(loopback::Type::Datagram, port);
    for (uint32_t i = 0; i < 30; ++i) {
        const std::string word(1 + i * 97 % 1400, char('a' + i % 26));
        g.udp(self, 5000, kGateway, port, bytes(word));
        loopback::Address who;
        CHECK(loopback::hear(server, who) == word);
        loopback::say(server, word + "!", &who);
        f = g.hear();
        CHECK(read(f, p, d) && p.from == kGateway && d.from == port && d.to == 5000 && text(d.data) == word + "!");
    }
    CHECK(g.frames.empty());
}

// Many datagrams at once: what the ring has no room for waits, and nothing is lost on the way.
TEST_CASE(a_flood) {
    Game g;
    uint16_t port = 0;
    loopback::Socket server = loopback::open(loopback::Type::Datagram, port);
    g.udp(kSelf, 5000, kGateway, port, bytes("begin"));
    loopback::Address who;
    CHECK(loopback::hear(server, who) == "begin");
    for (int i = 0; i < 40; ++i) loopback::say(server, std::to_string(i) + std::string(900, '.'), &who);
    for (int i = 0; i < 40; ++i) {
        const Frame f = g.hear();
        Packet p;
        Datagram d;
        CHECK(read(f, p, d) && text(d.data) == std::to_string(i) + std::string(900, '.'));
    }
}

TEST_MAIN_BEGIN
RUN(start);
if (!loopback::there()) return nue_test::failures() ? 1 : 77;
RUN(a_game);
RUN(a_flood);
TEST_MAIN_END
