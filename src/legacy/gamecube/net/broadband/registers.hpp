// The registers of the Ethernet chip, under the names of its data sheet (Macronix MX98728EC, whose sibling MX98730EC is in the adapter). Those of 16 bits have their low
// byte first.
#pragma once
#include <cstdint>

namespace nue::legacy::gamecube::bba {

enum Register : uint32_t {
    kNcra = 0x00, kNcrb = 0x01,                              // control
    kTrb = 0x03, kLtps = 0x04, kLrps = 0x05,                 // test; what became of the last frame sent, of the last one received
    kMpc = 0x06,                                             // frames that were lost
    kImr = 0x08, kIr = 0x09,                                 // interrupts: which ones, and what is waiting
    kBp = 0x0A, kTlbp = 0x0C, kTwp = 0x0E, kTrp = 0x12,      // pages of 256 bytes: where receiving begins, where sending begins, where the next frame to send is written, read
    kRxintt = 0x14, kRwp = 0x16, kRrp = 0x18, kRhbp = 0x1A,  // time until an interrupt; where the chip writes, where the guest reads, the last page
    kEeprom = 0x1C, kBict = 0x1D, kIordp = 0x1E,
    kPar = 0x20, kMar = 0x26,                                // the six bytes of the address, the 64 bits for groups
    kAnalog = 0x2E, kNwayc = 0x30, kNways = 0x31,            // the link: how it is agreed upon, and what came of it
    kGca = 0x32,
    kTwd = 0x34,                                             // port: the packet memory at TWP, to write
    kHipr = 0x3A, kLpc = 0x3B, kDmasr = 0x3C, kMisc1 = 0x3D,
    kTxFifoCount = 0x3E,
    kRrd = 0x40,                                             // port: the packet memory at RRP, to read
    kId1 = 0x44, kId2 = 0x46,
    kWrTxFifo = 0x48,                                        // port: the frame that is sent next
    kIord = 0x4C,                                            // port: the packet memory at IORDP, to read
    kMisc2 = 0x50, kHrPktCount = 0x52,
    kPhyMode = 0x5E, kPhyPeer = 0x5F,                        // not of the data sheet: names of libogc
};

enum : uint8_t {
    kReset = 0x01, kSt0 = 0x02, kSt1 = 0x04, kSr = 0x08, kLoopback = 0x30,                               // NCRA: from the packet memory, from the FIFO, receive
    kPr = 0x01, kPm = 0x04, kAb = 0x10,                                                                  // NCRB: every address, every group, everybody
    kFragI = 0x01, kRi = 0x02, kTi = 0x04, kRei = 0x08, kTei = 0x10, kFifoEi = 0x20, kRbfi = 0x80,       // IR, IMR
    kUnderflow = 0x20, kTerr = 0x80,                                                                     // LTPS
    kMf = 0x20,                                                                                          // LRPS: it was for a group
    kOwn = 0x80,                                                                                         // a frame to send: the chip's turn
    kEeld = 0x20,                                                                                        // EEPROM: load it again
    kAutoPub = 0x20, kCountEnable = 0x40,                                                                // GCA: pages of the ports do not advance; TXFIFOCNT is meant
    kTxFifoReset = 0x40,                                                                                 // MISC1
};

constexpr uint32_t kPage = 0x100, kPages = 16, kWindow = 0x2000;
constexpr uint32_t kFifoBytes = 1536;                        // "1.6K"

}  // namespace nue::legacy::gamecube::bba
