# nue_legacy_sh_interp: see README.md. Sources and tests are found by their names (src/legacy/mips/cmake/NueLegacyModules.cmake): nothing to add here for a new file.
nue_legacy_module(sh_interp sh "interp" PUBLIC nue_legacy_sh PRIVATE nue_sh_isa)
# Arithmetic in the guest's rounding, compiled as generated code is (nue_sh_generated_options), with warnings.
if(NOT MSVC)
    target_compile_options(nue_legacy_sh_interp PRIVATE -frounding-math -ffp-contract=off)
endif()
