// The device on the console's bus: which block an address belongs to, and how an access of one or two bytes becomes one of a register.
#include "nue_legacy/xbox/gfx/nv2a.hpp"

#include "device/chip.hpp"
#include "device/names.hpp"
#include "interface.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

struct Block {
    uint32_t first, bytes;
    Registers Chip::* words;
    uint32_t (*read)(Chip&, uint32_t offset);                       // null: the block is only remembered
    void (*write)(Chip&, uint32_t offset, uint32_t value);
};
constexpr Block kBlocks[] = {
    {0x000000, 0x1000, &Chip::pmc, pmc_read, pmc_write},
    {0x001000, 0x1000, &Chip::pbus, pbus_read, pbus_write},
    {0x002000, 0x2000, &Chip::pfifo, pfifo_read, pfifo_write},
    {0x007000, 0x1000, &Chip::prma, nullptr, nullptr},
    {0x008000, 0x1000, &Chip::pvideo, pvideo_read, pvideo_write},
    {0x009000, 0x1000, &Chip::ptimer, ptimer_read, ptimer_write},
    {0x00A000, 0x1000, &Chip::pcounter, nullptr, nullptr},
    {0x00B000, 0x1000, &Chip::pvpe, nullptr, nullptr},
    {0x00D000, 0x1000, &Chip::ptv, nullptr, nullptr},
    {0x100000, 0x1000, &Chip::pfb, pfb_read, pfb_write},
    {0x101000, 0x1000, &Chip::pstraps, nullptr, nullptr},
    {0x400000, 0x2000, &Chip::pgraph, pgraph_read, pgraph_write},
    {0x600000, 0x1000, &Chip::pcrtc, pcrtc_read, pcrtc_write},
    {0x680000, 0x1000, &Chip::pramdac, pramdac_read, pramdac_write},
};
const Block* find_block(uint32_t offset) {
    for (const Block& b : kBlocks) if (offset - b.first < b.bytes) return &b;
    return nullptr;
}

constexpr uint32_t kInstance = 0x700000, kUser = 0x800000;
bool is_vga(uint32_t offset) {
    const uint32_t block = offset & ~0xFFFu, port = offset & 0xFFF;
    return (block == 0x0C0000 || block == 0x601000 || block == 0x681000) && port >= 0x3C0 && port < 0x3E0;
}

constexpr uint32_t mask_of(uint32_t bytes) { return bytes >= 4 ? ~0u : (1u << 8 * bytes) - 1; }

}  // namespace

Chip::Chip(DeviceHost& h, Renderer& r, const GfxConfig& c) : host(h), renderer(r), config(c), unknowns(h) {
    pmc.set(kPmcEnable, ~0u);
    pbus_reset(*this);
    pfifo_reset(*this);
    pfb_reset(*this);
    pramdac_reset(*this);
    ptimer.set(0x9200, 1);
    ptimer.set(0x9210, 1);
    display.set_refresh(config.refresh);
}

Chip::~Chip() {
    fifo.stop();
    alive_.reset();
}

void Chip::later(uint64_t time, std::function<void()> f) {
    host.at(time, [alive = std::weak_ptr<int>(alive_), f = std::move(f)] { if (alive.lock()) f(); });
}

uint32_t Chip::read(uint32_t offset, uint32_t bytes) {
    offset &= 0x00FFFFFF;
    if ((offset & 3) + bytes > 4) {                                 // across two registers
        uint32_t value = 0;
        for (uint32_t n = 0; n < bytes; ++n) value |= read(offset + n, 1) << 8 * n;
        return value;
    }
    if (is_vga(offset)) {
        uint32_t value = 0;
        for (uint32_t n = 0; n < bytes; ++n) {
            uint8_t byte = 0;
            if (!vga.read((offset + n) & 0xFFF, display.in_blank(), byte)) unknowns.access(offset + n, false, 0);
            value |= uint32_t(byte) << 8 * n;
        }
        return value;
    }
    const uint32_t at = offset & ~3u;
    uint32_t word = 0;
    if (at >= kUser) word = user_read(*this, at - kUser);
    else if (at >= kInstance) word = pramin.get(at);
    else if (const Block* b = find_block(at)) word = b->read ? b->read(*this, at - b->first) : (this->*b->words).get(at);
    else unknowns.access(at, false, 0);
    return word >> 8 * (offset & 3) & mask_of(bytes);
}

void Chip::write(uint32_t offset, uint32_t bytes, uint32_t value) {
    offset &= 0x00FFFFFF;
    if ((offset & 3) + bytes > 4) {
        for (uint32_t n = 0; n < bytes; ++n) write(offset + n, 1, value >> 8 * n & 0xFF);
        return;
    }
    if (is_vga(offset)) {                                           // an index and its data may come in one store of two bytes
        for (uint32_t n = 0; n < bytes; ++n) if (!vga.write((offset + n) & 0xFFF, uint8_t(value >> 8 * n))) unknowns.access(offset + n, true, value);
        return;
    }
    const uint32_t at = offset & ~3u, shift = 8 * (offset & 3), mask = mask_of(bytes) << shift;
    value = (value << shift) & mask;
    if (at >= kUser) return user_write(*this, at - kUser, mask == ~0u ? value : (user_read(*this, at - kUser) & ~mask) | value);
    if (at >= kInstance) {
        pramin.set_bits(at, mask, value);
        instance_changes.fetch_add(1, std::memory_order_acq_rel);
        return;
    }
    const Block* b = find_block(at);
    if (!b) return unknowns.access(at, true, value);
    Registers& words = this->*b->words;
    if (!b->write) return words.set_bits(at, mask, value);
    // The bytes that the store leaves out keep their value; in a status register, where ones clear, they are zeros.
    const bool status = at - b->first == 0x100;
    b->write(*this, at - b->first, status ? value : (words.get(at) & ~mask) | value);
}

// ---- the public face

struct Nv2a::Impl {
    Impl(DeviceHost& host, std::unique_ptr<Renderer> own, const GfxConfig& config) : owned(std::move(own)), chip(host, *owned, config) {}
    Impl(DeviceHost& host, Renderer& renderer, const GfxConfig& config) : chip(host, renderer, config) {}
    std::unique_ptr<Renderer> owned;
    Chip chip;
};

Nv2a::Nv2a(DeviceHost& host, nue::d3d11x::Gpu& gpu, GfxConfig config) : impl_(new Impl(host, make_renderer(gpu, host), config)) {}
Nv2a::Nv2a(DeviceHost& host, Renderer& renderer, GfxConfig config) : impl_(new Impl(host, renderer, config)) {}
Nv2a::~Nv2a() = default;
uint32_t Nv2a::read(uint32_t offset, uint32_t bytes) { return impl_->chip.read(offset, bytes); }
void Nv2a::write(uint32_t offset, uint32_t bytes, uint32_t value) { impl_->chip.write(offset, bytes, value); }
void Nv2a::set_display(uint32_t width, uint32_t height, uint32_t pitch, uint32_t format) { impl_->chip.display.set_mode(width, height, pitch, format); }
void Nv2a::set_refresh(uint32_t hertz) { impl_->chip.display.set_refresh(hertz); }
void Nv2a::run(std::span<const uint32_t> words) { Fifo& fifo = impl_->chip.fifo; fifo.call([&] { fifo.run_words(words); }); }
void Nv2a::finish() { impl_->chip.fifo.finish(); }

}  // namespace nue::legacy::xbox::gfx
