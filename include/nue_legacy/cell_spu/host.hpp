// What an SPU program asks of the machine around it. The console implements it (src/legacy/ps3/spu); tests have their own.
#pragma once
#include "nue_legacy/cell_spu/context.h"

namespace nue::legacy::cell_spu {

// Channel numbers, as in the Cell Broadband Engine Architecture.
enum Channel : uint32_t {
    RdEventStat = 0, WrEventMask = 1, WrEventAck = 2, RdSigNotify1 = 3, RdSigNotify2 = 4, WrDec = 7, RdDec = 8, WrMSSyncReq = 9, RdEventMask = 11, RdTagMask = 12,
    RdMachStat = 13, WrSRR0 = 14, RdSRR0 = 15, MfcLsa = 16, MfcEah = 17, MfcEal = 18, MfcSize = 19, MfcTagId = 20, MfcCmd = 21, WrTagMask = 22, WrTagUpdate = 23,
    RdTagStat = 24, RdListStallStat = 25, WrListStallAck = 26, RdAtomicStat = 27, WrOutMbox = 28, RdInMbox = 29, WrOutIntrMbox = 30,
};

// Every call may block, may write to the local store, and may end the thread: it sets ctx.leave then, and the generated code returns at once with ctx.pc at the next
// instruction. Machine status and SRR0 (13, 14, 15) are answered by the SPU module and never arrive here.
class SPUHost {
public:
    virtual ~SPUHost() = default;
    virtual uint32_t read(SPUContext& ctx, uint32_t channel) = 0;                       // rdch
    virtual void write(SPUContext& ctx, uint32_t channel, uint32_t value) = 0;          // wrch
    virtual uint32_t count(SPUContext& ctx, uint32_t channel) = 0;                      // rchcnt
    // stop and stopd: `code` has 14 bits. The host answers and leaves ctx.leave at 0 to go on after it, or sets kEnded.
    virtual void stop(SPUContext& ctx, uint32_t code) = 0;
    virtual void halt(SPUContext& ctx) = 0;                                             // heq and the like: an assert of the program
    virtual bool event_pending(SPUContext&) { return false; }                           // an enabled event waits: taken as an interrupt where they are enabled
    // The words at `address` are not an instruction, or one this module does not know. Must set ctx.leave.
    virtual void illegal(SPUContext& ctx, uint32_t address, uint32_t word) = 0;
};

}  // namespace nue::legacy::cell_spu
