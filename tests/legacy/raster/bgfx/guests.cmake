# What some tests need besides the module: they look inside it. (No program for a guest is made here; the name is the one that CMake looks for.)
set(NUE_TEST_LINK_spirv nue_legacy_raster_spirv_cross)
set(NUE_TEST_LINK_state bgfx bx)
set(NUE_TEST_LINK_engine bgfx bx)
