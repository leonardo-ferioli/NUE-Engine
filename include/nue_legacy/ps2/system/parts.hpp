// How the parts of the EE's system use each other: the kernel (system/kernel), the DMA controller and timers (system/dmac, system/timers), the link to the I/O processor with its services (system/sif, system/services).
// Each part implements one of these and is given the others.
#pragma once

#include "nue_legacy/ps2/ps2.hpp"

namespace nue::legacy::ps2 {

// The EE's kernel, as the other parts need it. Everything runs on the machine's one host thread.
class EeKernel {
public:
    virtual ~EeKernel() = default;
    // A DMA channel finished (bit of D_STAT): the handlers that the program added for it (AddDmacHandler) run as an interrupt. The controller has already looked at the mask.
    virtual void dmac_interrupt(unsigned channel) = 0;
    // Guest functions run as an interrupt, soon: alarms, services that call back.
    virtual void interrupt_call(uint32_t function, uint32_t gp, uint32_t a0, uint32_t a1, uint32_t a2) = 0;
    virtual void signal_semaphore(int32_t id) = 0;
    // Replaces the program (LoadExecPS2, and LOADFILE when it loads an ELF to run).
    virtual void exec(const char* path, uint32_t argc, uint32_t argv) = 0;
};

// The DMA controller, as the kernel and SIF need it.
class DmaController {
public:
    virtual ~DmaController() = default;
    virtual void connect(unsigned channel, EeDmaPort& port) = 0;
    virtual void resume(unsigned channel) = 0;                             // the device can take more: goes on with a transfer that it cut short
    virtual void enable(unsigned channel, bool on) = 0;                    // the mask in D_STAT: _EnableDmac, _DisableDmac
    virtual bool enabled(unsigned channel) const = 0;
    // Ends a transfer that somebody else made (SIF writes EE memory itself): sets the registers as the controller would, the bit in D_STAT, and interrupts.
    virtual void complete(unsigned channel, uint32_t address, uint32_t quads) = 0;
    virtual bool armed(unsigned channel) const = 0;                        // started and waiting for data (channel 5 between two packets)
};

// The EE's side of SIF, which kernel calls 0x6B and 0x76 to 0x7A are about.
class Sif {
public:
    virtual ~Sif() = default;
    virtual uint32_t set_dma(EeContext& ctx, uint32_t transfers, uint32_t count) = 0;          // SifSetDma: an id
    virtual int32_t dma_stat(uint32_t id) = 0;                             // negative: done
    virtual void set_dchain() = 0;                                         // ready to receive the next packet
    virtual uint32_t set_reg(uint32_t reg, uint32_t value) = 0;
    virtual uint32_t get_reg(uint32_t reg) = 0;
};

// The EE as the I/O processor's side sees it (implemented by system/sif, given to ps2/iop): where `sifman` and `sifcmd` of the guest's modules end.
class EeSide {
public:
    virtual ~EeSide() = default;
    virtual void write(uint32_t ee_address, std::span<const uint8_t> bytes) = 0;       // sceSifSetDma: data into EE memory
    // A command packet for the program on the EE (sceSifSendCmd, the replies of the guest's RPC servers): it waits its turn for the receive buffer and arrives as the interrupt of DMA channel 5.
    virtual void packet(std::span<const uint8_t> command) = 0;
    // The registers that both processors see, by the numbers of SifGetReg: 1 main address, 2 sub address, 3 MSFLG, 4 SMFLG. For the last two `write_register` sets the bits given and clears none.
    virtual uint32_t read_register(uint32_t reg) = 0;
    virtual void write_register(uint32_t reg, uint32_t value) = 0;
    // A module registered an RPC server: programs whose bind was held because nobody had that number are answered now (IopSide::packet gets the bind again).
    virtual void server_registered(uint32_t id) = 0;
};

// The I/O processor as SIF sees it when a game's own modules run there (ps2/iop implements it). Without one, SIF answers with the services of this module only.
class IopSide {
public:
    virtual ~IopSide() = default;
    virtual uint8_t* memory(uint32_t address, uint32_t bytes) = 0;
    virtual bool packet(std::span<const uint8_t> command) = 0;             // a SIF command packet for the IOP (a bind or a call of a server that this layer does not have among them); false: nobody there wants it
    virtual uint32_t allocate(uint32_t bytes) = 0;
    virtual void release(uint32_t address) = 0;
    // LOADFILE: a module by its path. `result`: what its start function returned. Negative: an error of the IOP's.
    virtual int32_t load_module(const char* path, std::span<const uint8_t> arguments, int32_t* result) = 0;
    virtual void reboot(const char* arguments) = 0;
};

}  // namespace nue::legacy::ps2
