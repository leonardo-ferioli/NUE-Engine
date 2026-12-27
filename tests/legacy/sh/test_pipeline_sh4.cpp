// The guests of pipeline_guests.hpp, translated for the SH-4: control flow, delay slots, time, interrupts, other views of the memory, what cannot be translated.
#include "pipeline_sh4.h"
#include "holes_sh4.h"

#define PIPELINE_FILE NUE_GUEST_DIR_pipeline_sh4 "/pipeline_sh4.nshp"
#define PIPELINE_MODULE module
#define PIPELINE_RAM ram_of(SH_PROFILE)
#define HOLES_FILE NUE_GUEST_DIR_holes_sh4 "/holes_sh4.nshp"
#include "pipeline_run.hpp"
