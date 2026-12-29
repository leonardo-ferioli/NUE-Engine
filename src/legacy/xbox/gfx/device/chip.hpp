// The chip behind Nv2a: its register blocks, the FIFO, the classes, the display, and what they ask of each other.
//
// Two threads. The processor's calls read() and write() and the functions of time (DeviceHost::at). The FIFO's runs methods and is the only one that calls the renderer;
// without GfxConfig::threaded both are the same one. Between them: the registers, which are atomic words, and Fifo::call and post, which run a function where the FIFO
// runs. So the front end, the 2D classes and the bound objects need no lock.
#pragma once
#include "device/display.hpp"
#include "device/registers.hpp"
#include "device/timer.hpp"
#include "device/unknowns.hpp"
#include "device/vga.hpp"
#include "fifo/fifo.hpp"
#include "fifo/two_d.hpp"
#include "kelvin/front_end.hpp"
#include "nue_legacy/xbox/gfx/nv2a.hpp"

namespace nue::legacy::xbox::gfx {

struct Chip final : FrontEndLinks {
    Chip(DeviceHost& host, Renderer& renderer, const GfxConfig& config);
    ~Chip() override;

    uint32_t read(uint32_t offset, uint32_t bytes);
    void write(uint32_t offset, uint32_t bytes, uint32_t value);

    // The line is up while an enabled interrupt of an enabled block is pending. Any thread, after every change of either.
    void update_line();
    void raise(Registers& block, uint32_t bits) { block.raise(0x100, bits); update_line(); }        // every block has its status at 0x100 and its enable bits at 0x140
    uint32_t pending() const;                                       // PMC's status: one bit per block
    // DeviceHost::at, for a chip that may be gone by then.
    void later(uint64_t time, std::function<void()> f);

    // What the front end asks (fifo/links.cpp)
    PhysicalMemory& memory() override { return host.ram(); }
    Renderer& draws() override { return renderer; }
    uint32_t find_object(uint32_t handle) override;
    KelvinState::Dma memory_object(uint32_t instance) override;
    uint32_t instance_version() override { return instance_changes.load(std::memory_order_acquire); }
    void software_interrupt(uint32_t method, uint32_t parameter) override;
    void flip_counter(uint32_t method, uint32_t value) override;
    void flip_increment() override;
    void flip_stall() override;
    void clear_value(uint32_t method, uint32_t value) override;
    void unknown_method(uint32_t method) override { unknowns.method(0x97, method); }
    void say_once(const std::string& text) override { unknowns.once(text); }

    DeviceHost& host;
    Renderer& renderer;
    const GfxConfig config;
    Unknowns unknowns;

    Registers pmc{0x1000}, pbus{0x1000}, pfifo{0x2000}, pvideo{0x1000}, ptimer{0x1000}, pfb{0x1000}, pgraph{0x2000}, pcrtc{0x1000}, pramdac{0x1000};
    Registers prma{0x1000}, pcounter{0x1000}, pvpe{0x1000}, ptv{0x1000}, pstraps{0x1000};          // only remembered
    Registers pramin{0x100000};
    std::atomic<uint32_t> instance_changes{1};                      // stores to PRAMIN
    std::unordered_map<uint32_t, uint32_t> rdi;                     // the register window's other memories (pgraph_rdi.cpp)

    Timer timer{*this};
    Vga vga;
    Display display{*this};
    FrontEnd front_end{*this};
    TwoD two_d{*this};

private:
    std::mutex line_mutex_;
    bool line_ = false;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);

public:
    Fifo fifo{*this};                                               // last: its thread uses everything above
};

// A register block: `offset` of a 32-bit register inside it.
struct Known { uint32_t first, words = 1; };
template <size_t N> bool is_known(const Known (&list)[N], uint32_t offset) {
    for (const Known& k : list) if (offset >= k.first && offset < k.first + 4 * k.words) return true;
    return false;
}

uint32_t pmc_read(Chip&, uint32_t offset);
void pmc_write(Chip&, uint32_t offset, uint32_t value);
void pbus_reset(Chip&);
uint32_t pbus_read(Chip&, uint32_t offset);
void pbus_write(Chip&, uint32_t offset, uint32_t value);
void pfifo_reset(Chip&);
uint32_t pfifo_read(Chip&, uint32_t offset);
void pfifo_write(Chip&, uint32_t offset, uint32_t value);
uint32_t pvideo_read(Chip&, uint32_t offset);
void pvideo_write(Chip&, uint32_t offset, uint32_t value);
void pvideo_blank(Chip&);                                           // a buffer that another one has replaced is free again
Picture::Overlay pvideo_overlay(const Chip&);
uint32_t ptimer_read(Chip&, uint32_t offset);
void ptimer_write(Chip&, uint32_t offset, uint32_t value);
void pfb_reset(Chip&);
uint32_t pfb_read(Chip&, uint32_t offset);
void pfb_write(Chip&, uint32_t offset, uint32_t value);
void pgraph_reset(Chip&);
uint32_t pgraph_read(Chip&, uint32_t offset);
void pgraph_write(Chip&, uint32_t offset, uint32_t value);
uint32_t rdi_read(Chip&);
void rdi_write(Chip&, uint32_t value);
void context_load(Chip&);                                           // of the 3D class, from and to instance memory; where the FIFO runs
void context_store(Chip&);
uint32_t pcrtc_read(Chip&, uint32_t offset);
void pcrtc_write(Chip&, uint32_t offset, uint32_t value);
void pramdac_reset(Chip&);
void pramdac_mode(Chip&, uint32_t width, uint32_t height, uint32_t total_lines);
uint32_t pramdac_read(Chip&, uint32_t offset);
void pramdac_write(Chip&, uint32_t offset, uint32_t value);
uint32_t core_clock(const Chip&);                                   // hertz, from the PLL word in PRAMDAC
uint32_t user_read(Chip&, uint32_t offset);                         // from 0x800000: 0x10000 per channel
void user_write(Chip&, uint32_t offset, uint32_t value);

}  // namespace nue::legacy::xbox::gfx
