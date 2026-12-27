// The guests of the pipeline tests as the SH-2 with some of their functions translated and the others interpreted (interp_mixed.hpp).
#include "pipeline_sh2.h"

#define PIPELINE_FILE NUE_GUEST_DIR_pipeline_sh2 "/pipeline_sh2.nshp"
#define PIPELINE_MODULE module
#define PIPELINE_RAM ram_of(SH_PROFILE)
#include "interp_mixed.hpp"
