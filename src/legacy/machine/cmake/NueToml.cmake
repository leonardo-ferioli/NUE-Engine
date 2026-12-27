# nue_legacy_use_toml(): the header-only TOML reader (toml++, MIT) as the target nue_legacy_toml, for the configuration of a recompiler and for the project files that a loader reads. The file is the copy that
# the MIPS family brought (src/legacy/mips/third_party/tomlplusplus, docs/THIRD_PARTY_MIPS.md): a second one would say nothing new. docs/REQUESTS_sh8.md, J3, asks for a common place.
include_guard(GLOBAL)
function(nue_legacy_use_toml)
    if(TARGET nue_legacy_toml)
        return()
    endif()
    get_property(repository GLOBAL PROPERTY NUE_LEGACY_REPOSITORY)
    add_library(nue_legacy_toml INTERFACE)
    target_include_directories(nue_legacy_toml SYSTEM INTERFACE "${repository}/src/legacy/mips/third_party/tomlplusplus")
endfunction()
