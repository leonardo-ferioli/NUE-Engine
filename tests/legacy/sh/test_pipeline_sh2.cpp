// The guests of pipeline_guests.hpp, translated for the SH-2: control flow, delay slots, time, interrupts, other views of the memory, what cannot be translated.
#include "pipeline_sh2.h"
#include "holes_sh2.h"

#define PIPELINE_FILE NUE_GUEST_DIR_pipeline_sh2 "/pipeline_sh2.nshp"
#define PIPELINE_MODULE module
#define PIPELINE_RAM ram_of(SH_PROFILE)
#define HOLES_FILE NUE_GUEST_DIR_holes_sh2 "/holes_sh2.nshp"
#include "pipeline_run.hpp"
