// The PlayStation's geometry engine (coprocessor 2): 22 commands on 32 data and 32 control registers, in fixed point. Plain functions on the two arrays, which live in the guest thread's context.
// Moves have effects of their own (screen coordinates are a queue, IRGB and ORGB convert, LZCS counts), so registers are read and written through here too. Data registers: 0 VXY0, 1 VZ0, ..., 6 RGBC, 7 OTZ,
// 8-11 IR0-IR3, 12-15 SXY0-SXYP, 16-19 SZ0-SZ3, 20-22 RGB0-RGB2, 24-27 MAC0-MAC3, 28 IRGB, 29 ORGB, 30 LZCS, 31 LZCR. Control registers end in 31 FLAG.
#pragma once

#include <cstdint>

namespace nue::legacy::ps1::gte {

uint32_t read_data(const uint32_t data[32], unsigned reg);
void write_data(uint32_t data[32], unsigned reg, uint32_t value);
uint32_t read_control(const uint32_t control[32], unsigned reg);              // the 16-bit registers read sign extended
void write_control(uint32_t control[32], unsigned reg, uint32_t value);
void command(uint32_t data[32], uint32_t control[32], uint32_t word);         // the instruction word: bits 0-5 the command, 10 lm, 13-14 cv, 15-16 v, 17-18 mx, 19 sf

}  // namespace nue::legacy::ps1::gte
