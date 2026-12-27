// runtime_header of a PlayStation program (nue_mips_recomp): its memory, and its geometry engine.
#pragma once

#include "nue_legacy/ps1/gte/gte.hpp"
#include "nue_legacy/ps1/ps1.hpp"

#define MIPS_MEMORY ::nue::legacy::ps1::Memory

#define MIPS_GTE_COMMAND(at, word) ::nue::legacy::ps1::gte::command(ctx.cop2_data, ctx.cop2_control, uint32_t(word))
#define MIPS_GTE_READ_DATA(reg) ::nue::legacy::ps1::gte::read_data(ctx.cop2_data, reg)
#define MIPS_GTE_WRITE_DATA(reg, value) ::nue::legacy::ps1::gte::write_data(ctx.cop2_data, reg, value)
#define MIPS_GTE_READ_CONTROL(reg) ::nue::legacy::ps1::gte::read_control(ctx.cop2_control, reg)
#define MIPS_GTE_WRITE_CONTROL(reg, value) ::nue::legacy::ps1::gte::write_control(ctx.cop2_control, reg, value)
